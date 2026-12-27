// SPDX-License-Identifier: GPL-3.0-or-later
// Onboard 虚拟键盘适配：探测布局、构造启动命令、切换布局、运行时显隐。
#pragma once

#include <QString>
#include <QStringList>

#include "t9linux/process.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

struct OnboardLaunchOptions {
    QString layout;         // 空则使用默认布局（Phone 优先）；布局名不含 .onboard
    QString size;           // 可选 "宽x高"，例如 "1024x320"
    bool xidMode = false;   // 以 XEmbed 模式启动（--xid）
    QStringList extraArguments;
};

class OnboardAdapter {
public:
    explicit OnboardAdapter(const XdgPaths &paths = XdgPaths());

    /// 系统 onboard 可执行文件（布局发现与可用性判断仍以它为准）。
    QString executable() const;
    /// 项目软键盘包装器 t9-onboard：优先应用目录及其 ../bin，其次按 PATH / T9_SYSROOT 查找。
    QString wrapperExecutable() const;
    /// 上述查找逻辑的可测试入口：appDir 为空时只按 PATH / T9_SYSROOT 查找。
    static QString findWrapperExecutable(const QString &appDir, const XdgPaths &paths);
    bool isInstalled() const;
    /// 用户布局目录：$XDG_DATA_HOME/onboard/layouts（自定义 xiaobai-t9 布局优先安装位置）。
    QString userLayoutsDir() const;
    /// 系统布局目录候选（$XDG_DATA_DIRS/onboard/layouts，经 T9_SYSROOT 映射）。
    QStringList systemLayoutsDirs() const;
    /// 首个存在的布局目录（用户目录优先）；都不存在时返回用户布局目录。
    QString layoutsDir() const;
    /// 合并用户布局目录与系统布局目录下 *.onboard 的布局名（去掉扩展名、去重），按字母序。
    /// 同名布局以用户目录为准。
    QStringList availableLayouts() const;
    bool isLayoutAvailable(const QString &layout) const;
    /// xiaobai-t9 优先，其次 Phone，其次 Compact，其次首个可用布局；无可用布局返回空。
    QString defaultLayout() const;

    QString gsettingsExecutable() const;

    /// `gsettings set org.onboard layout <layout>`；不自动执行，仅构建命令。
    Command setLayoutCommand(const QString &layout, QString *error = nullptr) const;

    /// 构造 `t9-onboard --layout <layout> [--size WxH] [--xid] ...`（包装器不存在时回退到
    /// 系统 `onboard ...`）；仍以系统 onboard 可用且布局存在为前提。
    Command startCommand(const OnboardLaunchOptions &options = OnboardLaunchOptions(),
                         QString *error = nullptr) const;

    /// 以分离进程方式启动 Onboard。
    bool start(const OnboardLaunchOptions &options = OnboardLaunchOptions(),
               QString *error = nullptr) const;

    /// 通过会话总线服务 org.onboard.Onboard 判断是否运行。
    bool isRunning(QString *error = nullptr) const;

    /// 通过 D-Bus 显示/隐藏/切换 Onboard 键盘（方法 Show / Hide / ToggleVisible）。
    bool setVisible(bool visible, QString *error = nullptr) const;
    bool toggleVisible(QString *error = nullptr) const;

    static QString dbusService() { return QStringLiteral("org.onboard.Onboard"); }
    static QString dbusPath() { return QStringLiteral("/org/onboard/Onboard/Keyboard"); }
    static QString dbusInterface() { return QStringLiteral("org.onboard.Onboard.Keyboard"); }

private:
    bool callDbusMethod(const QString &method, QString *error) const;

    XdgPaths paths_;
};

} // namespace t9
