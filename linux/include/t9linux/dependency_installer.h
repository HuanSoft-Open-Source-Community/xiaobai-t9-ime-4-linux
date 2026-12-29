// SPDX-License-Identifier: GPL-3.0-or-later
// 可选依赖安装入口：普通环境构建 pkexec 提权命令；UOS 使用 apt download 下载到
// 临时目录后交给系统软件包安装器批量安装（无需开发者模式或管理员授权）。
#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include "t9linux/environment.h"
#include "t9linux/process.h"

namespace t9 {

/// UOS 本地下载安装流程的执行结果（不申请提权，不调用 sudo/pkexec）。
struct LocalPackageInstallResult {
    bool ok = false;
    bool launched = false;
    QString error;
    QString detail;
    QStringList warnings;
    QString downloadDirectory;
    QStringList packages;
    QStringList packageSpecs;
    QStringList debFiles;
    Command resolveCommand;
    Command downloadCommand;
    Command installerCommand;
    ProcessResult resolveProcess;
    ProcessResult downloadProcess;
};

class DependencyInstaller {
public:
    /// 校验包名合法性（Debian 风格：小写字母/数字开头，仅含小写字母、数字、+、.、-）。
    /// 拒绝空串、以 '-' 开头（防选项注入）以及空白/控制字符。
    static bool isValidPackageName(const QString &name);

    /// 将通用依赖包名转换为当前发行版默认软件源中可安装的包名。
    /// UOS 20 映射：rime-prelude/rime-essay → librime-data，rime-data-stroke → librime-data-stroke，
    /// libopencc-data → libopencc2-data，pkexec → policykit-1；默认源不提供的
    /// librime-plugin-lua/librime-plugin-octagram/fcitx5/fcitx5-rime 返回空串。其他环境原样返回。
    static QString packageForEnvironment(const Environment &environment, const QString &packageName);

    /// 根据环境探测结果给出缺失依赖对应的软件包名建议（去重、保持顺序）。
    /// missingSchemaIds 为共享 default.yaml 中列出但实际缺文件（或文件不完整）的方案 id；
    /// 按发行版映射到官方源中提供对应方案的软件包名（UOS 20：librime-data-{bopomofo,
    /// cangjie5,terra-pinyin} 等；Deepin/Debian：rime-data-*）；未知或没有对应包的方案跳过。
    /// 仅生成建议，不自动安装、不提权。
    static QStringList missingPackageSuggestions(const Environment &environment,
                                                 const QStringList &missingSchemaIds = QStringList());

    /// 构建 `pkexec <apt-get> install -y --no-install-recommends <packages...>`。
    /// packageManagerName 支持 "apt-get"、"apt"、"dnf"、"yum"；默认 "apt-get"。
    /// 仅返回命令对象；调用方必须由用户显式确认后才可执行。
    /// 任何包名不合法、pkexec 或包管理器缺失时返回无效 Command 并写入 error。
    static Command buildInstallCommand(const QStringList &packages,
                                       const QString &packageManagerName,
                                       const QProcessEnvironment &environment,
                                       QString *error = nullptr);

    static Command buildInstallCommand(const QStringList &packages, QString *error = nullptr);

    /// 判断当前环境是否可走“apt download 到临时目录 + 系统软件包安装器”流程。
    /// 需要 apt、apt-get 与 deepin-deb-installer（dde-deb-installer）。不执行任何命令。
    static bool supportsSystemPackageInstaller(const Environment &environment,
                                               const QProcessEnvironment &processEnvironment,
                                               QString *error = nullptr);

    /// 构造解析完整依赖下载列表的只读命令：
    /// `apt-get install --print-uris -y --no-install-recommends --reinstall <packages...>`。
    static Command buildDownloadListCommand(const QStringList &packages,
                                            const QString &packageManagerName,
                                            const QProcessEnvironment &processEnvironment,
                                            QString *error = nullptr);

    /// 构造 `apt download <packageSpecs...>`；调用方需设置 workingDirectory 为临时目录。
    static Command buildDownloadCommand(const QStringList &packageSpecs,
                                        const QString &downloadDirectory,
                                        const QProcessEnvironment &processEnvironment,
                                        QString *error = nullptr);

    /// 构造 `deepin-deb-installer <debFiles...>`。
    static Command buildSystemInstallerCommand(const Environment &environment,
                                               const QProcessEnvironment &processEnvironment,
                                               const QStringList &debFiles,
                                               QString *error = nullptr);

    /// 下载全部依赖到临时目录并异步启动系统软件包安装器进行批量安装。
    /// 临时目录保留给安装器读取 .deb；失败时清理本次创建的空/不完整目录。
    /// tempRoot 为空时依次使用 processEnvironment 的绝对 TMPDIR 与 QDir::tempPath()。
    static LocalPackageInstallResult installWithSystemPackageInstaller(
        const Environment &environment,
        const QStringList &packages,
        const QProcessEnvironment &processEnvironment,
        const QString &tempRoot = QString());
};

} // namespace t9
