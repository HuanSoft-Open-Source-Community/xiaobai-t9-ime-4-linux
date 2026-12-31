// SPDX-License-Identifier: GPL-3.0-or-later
// 软键盘背景图（Onboard）实现：仅写用户 XDG 配置目录；PNG 校验复用皮肤核心库；
// 保存走同目录临时文件 + 原子替换，失败保留旧文件且不残留临时文件。
#include "onboard_background.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <unistd.h>

#include "skin_image.h"
#include "skin_store.h"

namespace t9 {
namespace {

QString errnoText()
{
    return QString::fromLocal8Bit(std::strerror(errno));
}

/// 检查目录链（从 dir 向上最近的已存在路径）是否为真实目录且可写；不创建任何目录。
bool ancestorWritable(const QString &dir, QString *reason)
{
    QString parent = QFileInfo(dir).absolutePath();
    while (!parent.isEmpty()) {
        const QFileInfo info(parent);
        if (info.isSymLink() || info.exists()) {
            if (info.isSymLink() && !info.exists()) {
                if (reason) {
                    *reason = QStringLiteral("配置目录的上级路径是失效符号链接：%1").arg(parent);
                }
                return false;
            }
            if (!info.isDir()) {
                if (reason) {
                    *reason = QStringLiteral("无法创建配置目录：%1 不是目录").arg(parent);
                }
                return false;
            }
            if (::access(QFile::encodeName(parent).constData(), W_OK | X_OK) != 0) {
                if (reason) {
                    *reason = QStringLiteral("上级目录不可写，无法创建配置目录：%1（%2）").arg(parent, errnoText());
                }
                return false;
            }
            return true;
        }
        const QString up = info.absolutePath();
        if (up == parent) {
            break;
        }
        parent = up;
    }
    if (reason) {
        *reason = QStringLiteral("无法确定配置目录的可用上级目录：%1").arg(dir);
    }
    return false;
}

} // namespace

OnboardBackground::OnboardBackground(const XdgPaths &paths)
    : paths_(paths)
{
}

QString OnboardBackground::directory() const
{
    return paths_.configDir(QStringLiteral("t9linux"));
}

QString OnboardBackground::path() const
{
    const QString dir = directory();
    if (dir.isEmpty()) {
        return QString();
    }
    return dir + QStringLiteral("/onboard-background.png");
}

OnboardBackgroundStatus OnboardBackground::status(int previewSide) const
{
    OnboardBackgroundStatus result;
    result.path = path();
    if (result.path.isEmpty()) {
        result.state = OnboardBackgroundStatus::State::Unusable;
        result.error = QStringLiteral("XDG 配置目录不可用");
        return result;
    }
    const QFileInfo dirInfo(directory());
    if (dirInfo.isSymLink()) {
        // 配置目录本身是符号链接时不读取其中内容（与 writable/save 的拒绝策略一致）。
        result.state = OnboardBackgroundStatus::State::Unusable;
        result.error = QStringLiteral("配置目录是符号链接，已忽略");
        return result;
    }
    const QFileInfo fileInfo(result.path);
    if (fileInfo.isSymLink()) {
        // 不跟随符号链接读取；可清除（仅删除链接本身）。
        result.state = OnboardBackgroundStatus::State::Unusable;
        result.fileName = fileInfo.fileName();
        result.canClear = true;
        result.error = QStringLiteral("背景文件是符号链接，不会被读取");
        return result;
    }
    if (!fileInfo.exists()) {
        result.state = OnboardBackgroundStatus::State::NotSet;
        return result;
    }
    result.fileName = fileInfo.fileName();
    if (!fileInfo.isFile()) {
        result.state = OnboardBackgroundStatus::State::Unusable;
        result.error = QStringLiteral("背景路径不是常规文件，已忽略");
        return result;
    }
    result.canClear = true;
    result.size = fileInfo.size();
    if (result.size > kSkinMaxPngBytes) {
        result.state = OnboardBackgroundStatus::State::Unusable;
        result.error = QStringLiteral("背景文件超过 2 MiB 上限");
        return result;
    }

    QFile file(result.path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.state = OnboardBackgroundStatus::State::Unusable;
        result.error = QStringLiteral("无法读取背景文件：%1").arg(file.errorString());
        return result;
    }
    const QByteArray bytes = file.read(kSkinMaxPngBytes + 1);
    file.close();
    if (bytes.size() > kSkinMaxPngBytes) {
        result.size = bytes.size();
        result.state = OnboardBackgroundStatus::State::Unusable;
        result.error = QStringLiteral("背景文件超过 2 MiB 上限");
        return result;
    }
    result.size = bytes.size();

    QSize decodedSize;
    QString pngError;
    if (!skinValidatePngBytes(bytes, &decodedSize, &pngError)) {
        result.state = OnboardBackgroundStatus::State::Unusable;
        result.error = pngError.isEmpty() ? QStringLiteral("背景文件不是有效的 PNG") : pngError;
        return result;
    }
    QImage image;
    if (!image.loadFromData(bytes, "PNG")) {
        result.state = OnboardBackgroundStatus::State::Unusable;
        result.error = QStringLiteral("背景文件无法解码为 PNG 图片");
        return result;
    }
    if (previewSide > 0 && (image.width() > previewSide || image.height() > previewSide)) {
        image = image.scaled(previewSide, previewSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    result.preview = image;
    result.state = OnboardBackgroundStatus::State::Present;
    return result;
}

bool OnboardBackground::writable(QString *reason) const
{
    auto fail = [reason](const QString &message) {
        if (reason) {
            *reason = message;
        }
        return false;
    };
    const QString dir = directory();
    if (dir.isEmpty()) {
        return fail(QStringLiteral("XDG 配置目录不可用"));
    }
    const QFileInfo dirInfo(dir);
    if (dirInfo.isSymLink()) {
        return fail(QStringLiteral("配置目录是符号链接，拒绝写入：%1").arg(dir));
    }
    if (dirInfo.exists()) {
        if (!dirInfo.isDir()) {
            return fail(QStringLiteral("配置路径不是目录：%1").arg(dir));
        }
        if (::access(QFile::encodeName(dir).constData(), W_OK | X_OK) != 0) {
            return fail(QStringLiteral("配置目录不可写：%1（%2）").arg(dir, errnoText()));
        }
    } else {
        QString ancestorError;
        if (!ancestorWritable(dir, &ancestorError)) {
            return fail(ancestorError);
        }
    }
    const QFileInfo targetInfo(path());
    if (!targetInfo.isSymLink() && targetInfo.exists() && !targetInfo.isFile()) {
        return fail(QStringLiteral("背景路径不是常规文件，无法写入：%1").arg(path()));
    }
    if (reason) {
        reason->clear();
    }
    return true;
}

bool OnboardBackground::ensureDirectory(QString *error) const
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    const QString dir = directory();
    if (dir.isEmpty()) {
        return fail(QStringLiteral("XDG 配置目录不可用"));
    }
    const QFileInfo dirInfo(dir);
    if (dirInfo.isSymLink()) {
        return fail(QStringLiteral("配置目录是符号链接，拒绝写入：%1").arg(dir));
    }
    if (dirInfo.exists()) {
        if (!dirInfo.isDir()) {
            return fail(QStringLiteral("配置路径不是目录：%1").arg(dir));
        }
        return true;
    }
    QString ancestorError;
    if (!ancestorWritable(dir, &ancestorError)) {
        return fail(ancestorError);
    }
    if (!QDir().mkpath(dir)) {
        return fail(QStringLiteral("无法创建配置目录：%1").arg(dir));
    }
    // 只含当前用户可读写执行权限；创建后复核未被并发替换为符号链接。
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QFileInfo created(dir);
    if (created.isSymLink() || !created.isDir()) {
        return fail(QStringLiteral("无法创建配置目录：%1").arg(dir));
    }
    return true;
}

bool OnboardBackground::save(const QString &sourcePath, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (error) {
        error->clear();
    }
    const QString target = path();
    if (target.isEmpty()) {
        return fail(QStringLiteral("XDG 配置目录不可用，无法保存软键盘背景"));
    }

    QString validateError;
    if (!SkinStore::validatePngFile(sourcePath, &validateError)) {
        return fail(validateError.isEmpty() ? QStringLiteral("所选图片不是有效的 PNG 文件") : validateError);
    }
    QFile source(sourcePath);
    if (!source.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("无法读取所选图片：%1（%2）").arg(sourcePath, source.errorString()));
    }
    const QByteArray bytes = source.read(kSkinMaxPngBytes + 1);
    source.close();
    if (bytes.size() > kSkinMaxPngBytes) {
        return fail(QStringLiteral("图片文件超过 2 MiB 上限"));
    }
    QSize decodedSize;
    QString pngError;
    if (!skinValidatePngBytes(bytes, &decodedSize, &pngError)) {
        return fail(pngError.isEmpty() ? QStringLiteral("所选图片不是有效的 PNG 文件") : pngError);
    }
    return savePngBytes(bytes, error);
}

bool OnboardBackground::savePngBytes(const QByteArray &pngBytes, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (error) {
        error->clear();
    }
    const QString target = path();
    if (target.isEmpty()) {
        return fail(QStringLiteral("XDG 配置目录不可用，无法保存软键盘背景"));
    }
    if (pngBytes.size() > kSkinMaxPngBytes) {
        return fail(QStringLiteral("图片文件超过 2 MiB 上限"));
    }
    QSize decodedSize;
    QString pngError;
    if (!skinValidatePngBytes(pngBytes, &decodedSize, &pngError)) {
        return fail(pngError.isEmpty() ? QStringLiteral("所选图片不是有效的 PNG 文件") : pngError);
    }

    QString dirError;
    if (!ensureDirectory(&dirError)) {
        return fail(dirError);
    }
    const QString dir = directory();

    const QFileInfo targetInfo(target);
    if (!targetInfo.isSymLink() && targetInfo.exists() && !targetInfo.isFile()) {
        return fail(QStringLiteral("目标路径不是常规文件，拒绝写入：%1").arg(target));
    }

    // 同目录临时文件：NewOnly 保证不会跟随已有符号链接；失败重试新名字。
    static std::atomic<quint64> counter{0};
    QString temp;
    QFile file;
    bool opened = false;
    for (int attempt = 0; attempt < 8 && !opened; ++attempt) {
        temp = dir + QStringLiteral("/.onboard-background.png.tmp-%1-%2")
                          .arg(QCoreApplication::applicationPid())
                          .arg(counter.fetch_add(1));
        file.setFileName(temp);
        opened = file.open(QIODevice::WriteOnly | QIODevice::NewOnly);
    }
    if (!opened) {
        return fail(QStringLiteral("无法创建背景临时文件：%1（%2）").arg(temp, file.errorString()));
    }
    const qint64 written = file.write(pngBytes);
    if (written != pngBytes.size()) {
        const QString detail = file.errorString();
        file.close();
        QFile::remove(temp);
        return fail(QStringLiteral("写入背景临时文件失败：%1（%2）").arg(temp, detail));
    }
    file.flush();
    if (file.handle() >= 0) {
        ::fsync(file.handle());
    }
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.close();

    QString replaceError;
    bool replaced = false;
    if (replaceHandler_) {
        replaced = replaceHandler_(temp, target, &replaceError);
    } else if (::rename(QFile::encodeName(temp).constData(), QFile::encodeName(target).constData()) == 0) {
        replaced = true;
    } else {
        replaceError = QStringLiteral("原子替换失败：%1（%2）").arg(target, errnoText());
    }
    if (!replaced) {
        QFile::remove(temp);
        return fail(replaceError.isEmpty() ? QStringLiteral("原子替换背景文件失败：%1").arg(target) : replaceError);
    }
    return true;
}

bool OnboardBackground::clear(QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (error) {
        error->clear();
    }
    const QString target = path();
    if (target.isEmpty()) {
        return fail(QStringLiteral("XDG 配置目录不可用，无法清除软键盘背景"));
    }
    if (QFileInfo(directory()).isSymLink()) {
        return fail(QStringLiteral("配置目录是符号链接，拒绝写入：%1").arg(directory()));
    }
    const QFileInfo fileInfo(target);
    if (fileInfo.isSymLink()) {
        // 只删除链接本身，不触碰链接目标。
        if (QFile::remove(target)) {
            return true;
        }
        return fail(QStringLiteral("无法删除背景符号链接：%1").arg(target));
    }
    if (!fileInfo.exists()) {
        return true;
    }
    if (!fileInfo.isFile()) {
        return fail(QStringLiteral("背景路径不是常规文件，拒绝删除：%1").arg(target));
    }
    if (!QFile::remove(target)) {
        return fail(QStringLiteral("无法删除背景文件：%1").arg(target));
    }
    return true;
}

} // namespace t9
