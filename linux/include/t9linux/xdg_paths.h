// SPDX-License-Identifier: GPL-3.0-or-later
// XDG / HOME 路径解析与 fcitx 用户目录抽象。
#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include "t9linux/framework.h"

namespace t9 {

/// 遵循 XDG Base Directory 规范的路径计算器。
///
/// 所有路径在构造时从传入的环境快照解析，便于测试时完全隔离（不读写宿主真实目录）。
/// 可选环境变量 T9_SYSROOT 用作系统只读资源前缀（例如沙箱中指向 /run/host/rootfs），
/// 生产环境未设置时系统路径保持 /usr/... 原样。
class XdgPaths {
public:
    explicit XdgPaths(const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment());

    const QProcessEnvironment &environment() const { return env_; }

    QString home() const { return home_; }
    QString configHome() const { return configHome_; }
    QString dataHome() const { return dataHome_; }
    QString cacheHome() const { return cacheHome_; }
    QString stateHome() const { return stateHome_; }

    /// 例如 configDir("fcitx5") == ~/.config/fcitx5。
    QString configDir(const QString &appDir) const;
    /// 例如 dataDir("fcitx5") == ~/.local/share/fcitx5。
    QString dataDir(const QString &appDir) const;

    /// Rime 用户目录：fcitx5 -> $XDG_DATA_HOME/fcitx5/rime；fcitx4 -> $XDG_CONFIG_HOME/fcitx/rime。
    /// Unknown 返回空字符串（绝不猜测框架）。
    QString rimeUserDir(FcitxFramework framework) const;
    /// fcitx 配置目录：fcitx5 -> $XDG_CONFIG_HOME/fcitx5；fcitx4 -> $XDG_CONFIG_HOME/fcitx。
    QString fcitxConfigDir(FcitxFramework framework) const;
    /// fcitx profile 路径：<fcitxConfigDir>/profile。
    QString fcitxProfilePath(FcitxFramework framework) const;

    /// Onboard 用户配置目录（$XDG_CONFIG_HOME/onboard）。
    QString onboardConfigDir() const;
    /// 事务记录根目录（$XDG_STATE_HOME/t9linux/transactions）。
    QString transactionsDir() const;
    /// 跨进程部署/重载互斥锁文件路径（$XDG_STATE_HOME/t9linux/deploy.lock）。
    QString deployLockFilePath() const;
    /// 控制中心单实例锁文件路径（$XDG_RUNTIME_DIR/t9-settings/<uid>.lock，
    /// 回退 $XDG_STATE_HOME/t9linux/settings-instance.lock）。
    QString settingsInstanceLockFilePath() const;

    /// T9_SYSROOT 原始值（去掉末尾 '/'），未设置时为空。
    QString systemRoot() const { return sysroot_; }

    /// 把系统绝对路径映射到系统根之下。仅对 /usr、/etc、/var、/lib、/lib64、/bin、/sbin、/opt
    /// 开头且尚未位于 sysroot 内的路径加前缀；其它路径（例如 /tmp、/home 或测试夹具目录）原样返回。
    QString resolveSystemPath(const QString &absolutePath) const;

    /// XDG_DATA_DIRS（缺省 /usr/local/share:/usr/share），逐项经 resolveSystemPath 处理。
    QStringList dataDirs() const;
    /// 候选 Rime 共享数据目录（每个 dataDir + "/rime-data"），不检查是否存在。
    QStringList rimeSharedDataDirs() const;
    /// 候选 Onboard 布局目录（每个 dataDir + "/onboard/layouts"），不检查是否存在。
    QStringList onboardLayoutDirs() const;

private:
    QProcessEnvironment env_;
    QString home_;
    QString configHome_;
    QString dataHome_;
    QString cacheHome_;
    QString stateHome_;
    QString sysroot_;
};

} // namespace t9
