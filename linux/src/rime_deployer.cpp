// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/rime_deployer.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QThread>
#include <QElapsedTimer>
#include <QMutex>
#include <QMutexLocker>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <memory>
#include <unistd.h>

#include "t9linux/rime_patch.h"
#include "t9linux/transaction.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

namespace {

void setError(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
}

bool isExecutableFile(const QString &path)
{
    if (path.isEmpty()) {
        return false;
    }
    const QFileInfo info(path);
    return info.exists() && info.isFile() && info.isExecutable();
}

/// 校验并规范化绝对路径；拒绝相对路径与 ".." 段。
bool normalizeAbsolute(const QString &raw, QString *cleanOut, QString *error)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        setError(error, QStringLiteral("路径不能为空"));
        return false;
    }
    if (!trimmed.startsWith(QLatin1Char('/'))) {
        setError(error, QStringLiteral("路径必须为绝对路径：%1").arg(raw));
        return false;
    }
    const QStringList parts = trimmed.split(QLatin1Char('/'));
    QStringList out;
    for (const QString &part : parts) {
        if (part.isEmpty() || part == QLatin1String(".")) {
            continue;
        }
        if (part == QLatin1String("..")) {
            setError(error, QStringLiteral("路径不能包含 ..：%1").arg(raw));
            return false;
        }
        out.append(part);
    }
    *cleanOut = QLatin1Char('/') + out.join(QLatin1Char('/'));
    return true;
}

bool isSameOrUnder(const QString &path, const QString &root)
{
    if (root.isEmpty()) {
        return false;
    }
    return path == root || path.startsWith(root + QLatin1Char('/'));
}

QString detectSharedDir(const XdgPaths &paths)
{
    const QStringList candidates = paths.rimeSharedDataDirs();
    for (const QString &dir : candidates) {
        const QFileInfo info(dir);
        if (info.exists() && info.isDir()) {
            return dir;
        }
    }
    return QString();
}

QString truncateText(const QString &text, int limit)
{
    const QString trimmed = text.trimmed();
    if (trimmed.size() <= limit) {
        return trimmed;
    }
    return trimmed.left(limit) + QStringLiteral("…（已截断）");
}

/// 统计并归类 rime_deployer 日志：
///   - duplicate word definition / Encode failure：已知非致命（词典重复词条、个别词条编码失败）；
///   - "finished updating schemas: N success, M failure"：方案汇总，M > 0 为真实失败；
///   - 其他 E/F 级日志行：真实失败。
/// 注意：Encode failure 在 librime 中既可能以 W 级也可能以 E 级输出，必须先按内容判定。
void classifyDeployLog(const QString &text, RimeDeployResult *result)
{
    if (!result || text.isEmpty()) {
        return;
    }
    static const QRegularExpression summaryRe(
            QStringLiteral("finished updating schemas:\\s*(\\d+)\\s+success,\\s*(\\d+)\\s+failure"));
    static const QRegularExpression errorLevelRe(QStringLiteral("^[EF][0-9]{8}[[:space:]]"));
    int encodeCount = 0;
    int duplicateCount = 0;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }
        if (line.contains(QLatin1String("Encode failure"))) {
            ++encodeCount;
            continue;
        }
        if (line.contains(QLatin1String("duplicate word definition"))) {
            ++duplicateCount;
            continue;
        }
        const QRegularExpressionMatch summary = summaryRe.match(line);
        if (summary.hasMatch()) {
            result->schemaSuccess = summary.captured(1).toInt();
            result->schemaFailure = summary.captured(2).toInt();
            result->deploySummary = QStringLiteral("%1 success, %2 failure")
                                            .arg(result->schemaSuccess)
                                            .arg(result->schemaFailure);
            continue;
        }
        if (errorLevelRe.match(line).hasMatch()) {
            if (result->fatalLogMessages.size() < 20) {
                result->fatalLogMessages.append(truncateText(line, 500));
            }
        }
    }
    result->encodeFailureCount += encodeCount;
    result->duplicateWordCount += duplicateCount;
    result->nonFatalCount = result->encodeFailureCount + result->duplicateWordCount;
    result->nonFatalMessages.clear();
    if (result->duplicateWordCount > 0) {
        result->nonFatalMessages.append(
                QStringLiteral("duplicate word definition × %1 条（非致命：重复词条已忽略）")
                        .arg(result->duplicateWordCount));
    }
    if (result->encodeFailureCount > 0) {
        result->nonFatalMessages.append(
                QStringLiteral("Encode failure × %1 条（非致命：个别词条编码失败已跳过）")
                        .arg(result->encodeFailureCount));
    }
}

/// 判定某条 E 行是否属于 fcitx-rime 的 userdb / LOCK / 恢复任务故障。
/// 依据 UOS 20 日志 rime.fcitx-rime.ERROR（level_db.cc:242/253/277、
/// user_db_recovery_task.cc:48/53）与 librime 1.4.0 的日志前缀 [IWEF]mmdd。
bool isEngineUserDbFailureLine(const QString &line)
{
    static const QRegularExpression errorLevelRe(QStringLiteral("^[EF][0-9]{8}[[:space:]]"));
    if (!errorLevelRe.match(line).hasMatch()) {
        return false;
    }
    return line.contains(QLatin1String("user_db_recovery_task"))
        || line.contains(QLatin1String(".userdb"))
        || line.contains(QLatin1String("userdb/LOCK"))
        || line.contains(QLatin1String("Error opening db"))
        || line.contains(QLatin1String("db recovery failed"))
        || line.contains(QLatin1String("Error creating db"))
        || line.contains(QLatin1String("Error removing db"));
}

QString lockFilePathFor(const RimeDeployRequest &request, const XdgPaths &paths)
{
    if (!request.lockFilePath.trimmed().isEmpty()) {
        return request.lockFilePath.trimmed();
    }
    return DeployMutex::defaultLockFilePath(paths.environment());
}

} // namespace

/// 进程内每个规范化锁路径一份全局互斥与持有计数：
/// POSIX fcntl(F_SETLK) 记录锁按进程粒度生效，同一进程不同线程 open() 得到的
/// fd 之间不会互斥；且同进程内不同 DeployMutex 实例各自关闭 fd 时会释放整个
/// 进程的记录锁，导致外层仍持锁时被提前解锁。这里以进程级单一 fd + 全局计数
/// 补齐跨线程与嵌套实例语义，fd 仅在全局计数归零时解锁并关闭。
struct DeployMutex::ProcessLockState {
    QMutex mutex;
    std::map<QString, int> holders;
    std::map<QString, int> fds;
};

DeployMutex::ProcessLockState &DeployMutex::processState()
{
    static ProcessLockState state;
    return state;
}

DeployMutex::DeployMutex(QString lockFilePath)
    : lockFilePath_(std::move(lockFilePath))
{
}

DeployMutex::~DeployMutex()
{
    unlock();
}

QString DeployMutex::defaultLockFilePath(const QProcessEnvironment &environment)
{
    const XdgPaths paths(environment);
    return paths.stateHome() + QStringLiteral("/t9linux/deploy.lock");
}

bool DeployMutex::isLockContentionError(const QString &message)
{
    return message.contains(QStringLiteral("EAGAIN"))
        || message.contains(QStringLiteral("EACCES"))
        || message.contains(QStringLiteral("正在被其他部署"))
        || message.contains(QStringLiteral("deploy lock"));
}

bool DeployMutex::tryLock(int waitMs, QString *error)
{
    if (lockFilePath_.isEmpty()) {
        setError(error, QStringLiteral("互斥锁文件路径为空"));
        return false;
    }
    const QFileInfo fileInfo(lockFilePath_);
    const QString canonicalPath = fileInfo.absoluteFilePath();
    ProcessLockState &state = processState();
    if (fd_ >= 0) {
        QMutexLocker guard(&state.mutex);
        ++recursion_;
        return true;
    }
    // 进程内串行化整个「检查持有计数 + F_SETLK 尝试」窗口：POSIX fcntl 记录锁
    // 按进程粒度生效，同一进程内两个不同实例若各自 F_SETLK 会互相覆盖而误判
    // 成功。因此用进程级全局计数表达「本进程某路径已被某个 DeployMutex 持有」：
    // 同一实例递归加锁直接返回，不同实例必须视为竞争并等待，绝不共享 fd。
    QMutexLocker guard(&state.mutex);
    const QString contentionMessage = QStringLiteral("部署互斥锁 %1 正在被其他部署占用，请稍后重试")
                                              .arg(canonicalPath);
    const int effectiveWait = waitMs > 0 ? waitMs : 0;
    QElapsedTimer timer;
    timer.start();
    const QByteArray nativePath = QFile::encodeName(canonicalPath);
    for (;;) {
        auto held = state.holders.find(canonicalPath);
        if (held != state.holders.end() && held->second > 0) {
            if (timer.elapsed() >= effectiveWait) {
                setError(error, contentionMessage);
                return false;
            }
            guard.unlock();
            QThread::msleep(10);
            guard.relock();
            continue;
        }

        if (!QDir().mkpath(fileInfo.absolutePath())) {
            setError(error, QStringLiteral("无法创建互斥锁目录：%1").arg(fileInfo.absolutePath()));
            return false;
        }
        // 不使用 O_TRUNC：截断锁文件会改变 inode/冲突标识，使同一路径的
        // 其它进程不再与本进程持有的 POSIX 记录锁冲突。
        const int fd = ::open(nativePath.constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
        if (fd < 0) {
            setError(error, QStringLiteral("无法打开互斥锁文件 %1：%2")
                                    .arg(canonicalPath, QString::fromLocal8Bit(std::strerror(errno))));
            return false;
        }
        struct flock lock;
        std::memset(&lock, 0, sizeof(lock));
        lock.l_type = F_WRLCK;
        lock.l_whence = SEEK_SET;
        lock.l_start = 0;
        lock.l_len = 0;
        const int rc = ::fcntl(fd, F_SETLK, &lock);
        if (rc == 0) {
            state.fds[canonicalPath] = fd;
            state.holders[canonicalPath] = 1;
            fd_ = fd;
            recursion_ = 1;
            return true;
        }
        ::close(fd);
        if (errno != EACCES && errno != EAGAIN) {
            setError(error, QStringLiteral("获取部署互斥锁 %1 失败：%2")
                                    .arg(canonicalPath, QString::fromLocal8Bit(std::strerror(errno))));
            return false;
        }
        if (timer.elapsed() >= effectiveWait) {
            setError(error, contentionMessage);
            return false;
        }
        guard.unlock();
        QThread::msleep(10);
        guard.relock();
    }
}

void DeployMutex::unlock()
{
    if (fd_ < 0) {
        return;
    }
    if (recursion_ > 1) {
        --recursion_;
        return;
    }
    ProcessLockState &state = processState();
    const QString key = QFileInfo(lockFilePath_).absoluteFilePath();
    const int fd = fd_;
    fd_ = -1;
    recursion_ = 0;
    {
        QMutexLocker guard(&state.mutex);
        auto held = state.holders.find(key);
        if (held != state.holders.end() && held->second > 1) {
            --held->second;
            return;
        }
        state.holders.erase(key);
        state.fds.erase(key);
    }
    struct flock lock;
    std::memset(&lock, 0, sizeof(lock));
    lock.l_type = F_UNLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = 0;
    lock.l_len = 0;
    ::fcntl(fd, F_SETLK, &lock);
    ::close(fd);
}

QString RimeDeployer::resolveDeployer(const QProcessEnvironment &environment)
{
    const QString found = Executables::find(QStringLiteral("rime_deployer"), environment);
    if (!found.isEmpty() && isExecutableFile(found)) {
        return found;
    }
    // 某些发行版把 rime_deployer 放在 librime 的 libexec/库目录旁，补充探测。
    const XdgPaths paths(environment);
    const QStringList extraCandidates = {
        paths.resolveSystemPath(QStringLiteral("/usr/lib/rime/rime_deployer")),
        paths.resolveSystemPath(QStringLiteral("/usr/lib/x86_64-linux-gnu/rime/rime_deployer")),
        paths.resolveSystemPath(QStringLiteral("/usr/libexec/rime/rime_deployer")),
        paths.resolveSystemPath(QStringLiteral("/usr/libexec/rime_deployer")),
    };
    for (const QString &candidate : extraCandidates) {
        if (isExecutableFile(candidate)) {
            return candidate;
        }
    }
    return QString();
}

QStringList RimeDeployer::sharedDataDirs(const XdgPaths &paths)
{
    QStringList existing;
    const QStringList candidates = paths.rimeSharedDataDirs();
    for (const QString &dir : candidates) {
        const QFileInfo info(dir);
        if (info.exists() && info.isDir()) {
            if (!existing.contains(dir)) {
                existing.append(dir);
            }
        }
    }
    return existing;
}

QString RimeDeployer::detectSharedDataDir(const XdgPaths &paths)
{
    return detectSharedDir(paths);
}

Command RimeDeployer::buildBuildCommand(const RimeDeployRequest &request,
                                        const QProcessEnvironment &environment,
                                        QString *error)
{
    if (error) {
        error->clear();
    }
    const XdgPaths paths(environment);

    QString userDir;
    if (!normalizeAbsolute(request.userDataDir, &userDir, error)) {
        return Command();
    }
    const QFileInfo userInfo(userDir);
    if (userInfo.exists() && !userInfo.isDir()) {
        setError(error, QStringLiteral("Rime 用户目录不是目录：%1").arg(userDir));
        return Command();
    }

    QString sharedDir;
    const QString sharedRaw = request.sharedDataDir.trimmed().isEmpty()
                                  ? detectSharedDir(paths)
                                  : request.sharedDataDir;
    if (!normalizeAbsolute(sharedRaw, &sharedDir, error)) {
        if (sharedRaw.trimmed().isEmpty() && error) {
            *error = QStringLiteral("未找到 Rime 共享数据目录（/usr/share/rime-data）");
        }
        return Command();
    }
    const QFileInfo sharedInfo(sharedDir);
    if (!sharedInfo.exists() || !sharedInfo.isDir()) {
        setError(error, QStringLiteral("Rime 共享数据目录不存在：%1").arg(sharedDir));
        return Command();
    }
    if (!QFileInfo(sharedDir + QStringLiteral("/default.yaml")).isFile()) {
        setError(error, QStringLiteral("Rime 共享数据目录缺少 default.yaml：%1").arg(sharedDir));
        return Command();
    }
    if (isSameOrUnder(userDir, sharedDir)) {
        setError(error, QStringLiteral("Rime 用户目录不能位于共享数据目录内：%1").arg(userDir));
        return Command();
    }
    QString protectedReason;
    if (FileTransaction::isProtectedPath(userDir, paths, &protectedReason)) {
        setError(error, QStringLiteral("Rime 用户目录不可写入：%1").arg(protectedReason));
        return Command();
    }

    QString stagingDir;
    if (!request.stagingDir.trimmed().isEmpty()) {
        if (!normalizeAbsolute(request.stagingDir, &stagingDir, error)) {
            return Command();
        }
        const QFileInfo stagingInfo(stagingDir);
        if (stagingInfo.exists() && !stagingInfo.isDir()) {
            setError(error, QStringLiteral("Rime staging 路径不是目录：%1").arg(stagingDir));
            return Command();
        }
        if (isSameOrUnder(stagingDir, sharedDir) || isSameOrUnder(sharedDir, stagingDir)
            || stagingDir == userDir) {
            setError(error, QStringLiteral("Rime staging 目录不能与用户目录或共享目录重叠"));
            return Command();
        }
        if (FileTransaction::isProtectedPath(stagingDir, paths, &protectedReason)) {
            setError(error, QStringLiteral("Rime staging 目录不可写入：%1").arg(protectedReason));
            return Command();
        }
    }

    QString deployer;
    if (!request.deployerPath.trimmed().isEmpty()) {
        const QString explicitPath = request.deployerPath.trimmed();
        if (!isExecutableFile(explicitPath)) {
            setError(error, QStringLiteral("指定的 rime_deployer 不可执行：%1").arg(explicitPath));
            return Command();
        }
        deployer = explicitPath;
    } else {
        deployer = resolveDeployer(environment);
        if (deployer.isEmpty()) {
            setError(error, QStringLiteral("未找到 rime_deployer 可执行文件"));
            return Command();
        }
    }

    Command command;
    command.program = deployer;
    command.arguments = QStringList() << QStringLiteral("--build") << userDir << sharedDir;
    if (!stagingDir.isEmpty()) {
        command.arguments << stagingDir;
    }
    return command;
}

Command RimeDeployer::buildAddSchemaCommand(const QString &userDataDir,
                                            const QStringList &schemaIds,
                                            const QString &deployerPath,
                                            const QProcessEnvironment &environment,
                                            QString *error)
{
    if (error) {
        error->clear();
    }
    QString userDir;
    if (!normalizeAbsolute(userDataDir, &userDir, error)) {
        return Command();
    }
    const QFileInfo userInfo(userDir);
    if (!userInfo.exists() || !userInfo.isDir()) {
        setError(error, QStringLiteral("Rime 用户目录不存在：%1").arg(userDir));
        return Command();
    }
    if (schemaIds.isEmpty()) {
        setError(error, QStringLiteral("至少需要一个 schema 标识"));
        return Command();
    }
    QStringList uniqueIds;
    for (const QString &schemaId : schemaIds) {
        if (!RimeCustomPatch::isValidSchemaId(schemaId)) {
            setError(error, QStringLiteral("schema 标识不合法：%1").arg(schemaId));
            return Command();
        }
        if (!uniqueIds.contains(schemaId)) {
            uniqueIds.append(schemaId);
        }
    }
    QString deployer;
    if (!deployerPath.trimmed().isEmpty()) {
        if (!isExecutableFile(deployerPath.trimmed())) {
            setError(error, QStringLiteral("指定的 rime_deployer 不可执行：%1").arg(deployerPath));
            return Command();
        }
        deployer = deployerPath.trimmed();
    } else {
        deployer = resolveDeployer(environment);
        if (deployer.isEmpty()) {
            setError(error, QStringLiteral("未找到 rime_deployer 可执行文件"));
            return Command();
        }
    }
    Command command;
    command.program = deployer;
    command.arguments = QStringList() << QStringLiteral("--add-schema");
    command.arguments.append(uniqueIds);
    command.workingDirectory = userDir;
    return command;
}

RimeDeployResult RimeDeployer::deployWithRunner(const RimeDeployRequest &request,
                                                const ProcessRunner &runner,
                                                const QProcessEnvironment &environment)
{
    RimeDeployResult result;
    result.userDataDir = request.userDataDir;
    const XdgPaths paths(environment);
    result.sharedDataDir = request.sharedDataDir.trimmed().isEmpty()
                               ? detectSharedDir(paths)
                               : request.sharedDataDir.trimmed();
    result.stagingDir = request.stagingDir.trimmed();

    QString error;
    const Command command = buildBuildCommand(request, environment, &error);
    if (!command.isValid()) {
        result.error = error.isEmpty() ? QStringLiteral("无法构建 rime_deployer 命令") : error;
        return result;
    }
    result.commandDisplay = command.displayString();
    if (!runner) {
        result.error = QStringLiteral("未提供命令执行器");
        return result;
    }
    const int timeoutMs = request.timeoutMs > 0 ? request.timeoutMs : 180000;
    DeployMutex mutex(lockFilePathFor(request, paths));
    QString lockError;
    // 交互快速失败保持 1500ms；长流程在 request.timeoutMs 内有限等待，且上限受控。
    const int lockWaitMs = request.timeoutMs > 0 ? qMin(request.timeoutMs, 30000) : 1500;
    if (!mutex.tryLock(lockWaitMs, &lockError)) {
        result.error = lockError.isEmpty() ? QStringLiteral("部署互斥获取失败") : lockError;
        return result;
    }
    result.attempted = true;
    const ProcessResult process = runner(command, timeoutMs);
    result.process = process;
    // 同时检查 stdout 与 stderr：rime_deployer 的日志通常写到 stderr，不同版本/重定向下可能混入 stdout。
    const QString combinedLog = process.stdoutText() + QLatin1Char('\n') + process.stderrText();
    classifyLog(combinedLog, &result);
    // 引擎侧 E 行（rime.fcitx-rime.ERROR / fcitx stderr）同样必须归类，防止退出 0 却假成功。
    classifyEngineLog(combinedLog, &result);
    const bool logReportsFailure = !result.fatalLogMessages.isEmpty() || result.schemaFailure > 0
        || result.engineUserDbFailureCount > 0;
    if (process.success() && !logReportsFailure) {
        result.success = true;
        result.warnings.append(result.nonFatalMessages);
        // 兼容旧版或精简 deployer：stderr 中没有日志级别前缀的普通提示行原样作为警告保留；
        // 带 I/W/E 级别前缀的日志行（信息、已归类的非致命项与汇总行）不再淹没警告列表。
        static const QRegularExpression leveledRe(QStringLiteral("^[IWE][0-9]{8}[[:space:]]"));
        const QStringList stderrLines = process.stderrText().split(QLatin1Char('\n'));
        for (const QString &rawLine : stderrLines) {
            const QString line = rawLine.trimmed();
            if (line.isEmpty() || leveledRe.match(line).hasMatch()
                || line.contains(QLatin1String("finished updating schemas:"))
                || line.contains(QLatin1String("Encode failure"))
                || line.contains(QLatin1String("duplicate word definition"))) {
                continue;
            }
            result.warnings.append(truncateText(line, 500));
        }
        return result;
    }
    if (process.success() && logReportsFailure) {
        QString detail;
        if (result.schemaFailure > 0) {
            detail = QStringLiteral("方案更新结果 %1").arg(result.deploySummary);
        }
        if (!result.fatalLogMessages.isEmpty()) {
            const QString firstError = result.fatalLogMessages.first();
            detail = detail.isEmpty() ? firstError : detail + QStringLiteral("；") + firstError;
        }
        if (result.engineUserDbFailureCount > 0) {
            const QString engineHint = QStringLiteral("用户词库被占用/重启 fcitx 后重试：%1")
                                               .arg(result.engineUserDbFailureMessages.first());
            detail = detail.isEmpty() ? engineHint : detail + QStringLiteral("；") + engineHint;
        }
        result.error = QStringLiteral("rime_deployer 退出码为 0，但日志报告部署失败：%1")
                               .arg(truncateText(detail, 800));
        return result;
    }
    if (process.timedOut) {
        result.error = QStringLiteral("rime_deployer 部署超时（%1 ms）：%2")
                           .arg(timeoutMs)
                           .arg(result.commandDisplay);
    } else if (!process.started) {
        result.error = QStringLiteral("无法启动 rime_deployer：%1")
                           .arg(process.errorString.isEmpty() ? result.commandDisplay
                                                              : process.errorString);
    } else {
        const QString detail = process.stderrText().trimmed().isEmpty()
                                   ? process.stdoutText().trimmed()
                                   : process.stderrText().trimmed();
        result.error = QStringLiteral("rime_deployer 部署失败（退出码 %1）：%2")
                           .arg(process.exitCode)
                           .arg(truncateText(detail, 800));
    }
    if (result.engineUserDbFailureCount > 0) {
        result.error += QStringLiteral("；引擎侧 UserDB/恢复失败 %1 条（用户词库被占用/重启 fcitx 后重试）：%2")
                                .arg(result.engineUserDbFailureCount)
                                .arg(truncateText(result.engineUserDbFailureMessages.first(), 500));
    }
    return result;
}

void RimeDeployer::classifyLog(const QString &text, RimeDeployResult *result)
{
    classifyDeployLog(text, result);
}

void RimeDeployer::classifyEngineLog(const QString &text, RimeDeployResult *result)
{
    if (!result || text.isEmpty()) {
        return;
    }
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (!isEngineUserDbFailureLine(line)) {
            continue;
        }
        ++result->engineUserDbFailureCount;
        if (result->engineUserDbFailureMessages.size() < 20) {
            result->engineUserDbFailureMessages.append(truncateText(line, 500));
        }
    }
}

RimeDeployResult RimeDeployer::deploy(const RimeDeployRequest &request)
{
    return deploy(request, QProcessEnvironment::systemEnvironment());
}

RimeDeployResult RimeDeployer::deploy(const RimeDeployRequest &request,
                                      const QProcessEnvironment &environment)
{
    const ProcessRunner runner = [](const Command &command, int timeoutMs) {
        return Process::run(command, timeoutMs);
    };
    return deployWithRunner(request, runner, environment);
}

} // namespace t9
