// SPDX-License-Identifier: GPL-3.0-or-later
// Rime 部署适配：只调用 rime_deployer 读取共享数据、写入用户目录，绝不修改共享目录。
#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include "t9linux/process.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

struct RimeDeployRequest {
    QString userDataDir;              // 必填：Rime 用户数据目录
    QString sharedDataDir;            // 可选：共享数据目录；空则自动选择第一个存在的 /usr/share/rime-data
    QString stagingDir;               // 可选：--build 的第三个参数（staging 目录）
    QString deployerPath;             // 可选：显式指定 rime_deployer；空则自动解析
    int timeoutMs = 180000;
};

struct RimeDeployResult {
    bool attempted = false;
    bool success = false;
    QString error;
    QStringList warnings;
    ProcessResult process;
    QString userDataDir;
    QString sharedDataDir;
    QString stagingDir;
    QString commandDisplay;
    // 日志分类（不改变退出码语义，但日志明确报告失败时 success 为 false）：
    //   - duplicate word definition / Encode failure 是已知非致命告警（词典重复词条、
    //     个别词条编码失败会被跳过），计入 nonFatalCount / nonFatalMessages；
    //   - 其他 E/F 级日志行与 "N success, M failure"（M > 0）视为真实失败，
    //     计入 fatalLogMessages / schemaFailure。
    int nonFatalCount = 0;
    int encodeFailureCount = 0;
    int duplicateWordCount = 0;
    QStringList nonFatalMessages;
    QStringList fatalLogMessages;
    int schemaSuccess = -1;
    int schemaFailure = -1;
    QString deploySummary;
};

class RimeDeployer {
public:
    /// 解析 rime_deployer 可执行文件路径；找不到返回空。
    static QString resolveDeployer(const QProcessEnvironment &environment);

    /// 候选且实际存在的共享 Rime 数据目录列表。
    static QStringList sharedDataDirs(const XdgPaths &paths = XdgPaths());
    /// 第一个存在的共享数据目录；没有返回空。
    static QString detectSharedDataDir(const XdgPaths &paths = XdgPaths());

    /// 构造 `rime_deployer --build <user> <shared> [staging]`；参数不合法时返回无效 Command。
    static Command buildBuildCommand(const RimeDeployRequest &request,
                                     const QProcessEnvironment &environment,
                                     QString *error = nullptr);

    /// 构造 `rime_deployer --add-schema <id>...`（工作目录设为 userDataDir）。
    /// 说明：核心安装流程使用 RimeCustomPatch 自行合并，不依赖该命令。仅作诊断/兼容用途。
    static Command buildAddSchemaCommand(const QString &userDataDir,
                                         const QStringList &schemaIds,
                                         const QString &deployerPath = QString(),
                                         const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment(),
                                         QString *error = nullptr);

    static RimeDeployResult deploy(const RimeDeployRequest &request);
    static RimeDeployResult deploy(const RimeDeployRequest &request,
                                   const QProcessEnvironment &environment);
    static RimeDeployResult deployWithRunner(const RimeDeployRequest &request,
                                             const ProcessRunner &runner,
                                             const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment());

    /// 对 rime_deployer 的输出做日志分类（供部署结果展示与单元测试使用）。
    static void classifyLog(const QString &text, RimeDeployResult *result);
};

} // namespace t9
