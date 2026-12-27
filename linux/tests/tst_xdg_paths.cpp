// SPDX-License-Identifier: GPL-3.0-or-later
// XdgPaths 单元测试：XDG/HOME 回退、fcitx4/fcitx5 用户目录、sysroot 映射与只读系统路径解析。
#include "test_support.h"

#include "t9linux/framework.h"
#include "t9linux/xdg_paths.h"

using namespace t9;
using namespace t9test;

int main()
{
    Context ctx;
    const QString root = testRoot(QStringLiteral("xdg_paths"));

    // 1. 显式 XDG 变量（含尾部斜杠）优先。
    QProcessEnvironment env = baseEnv(root);
    env.insert(QStringLiteral("HOME"), root + QStringLiteral("/home/"));
    env.insert(QStringLiteral("XDG_CONFIG_HOME"), root + QStringLiteral("/cfg/"));
    env.insert(QStringLiteral("XDG_DATA_HOME"), root + QStringLiteral("/data/"));
    env.insert(QStringLiteral("XDG_CACHE_HOME"), root + QStringLiteral("/cache/"));
    env.insert(QStringLiteral("XDG_STATE_HOME"), root + QStringLiteral("/state/"));
    XdgPaths explicitPaths(env);
    T9_CHECK_EQ(ctx, explicitPaths.home(), root + QStringLiteral("/home"));
    T9_CHECK_EQ(ctx, explicitPaths.configHome(), root + QStringLiteral("/cfg"));
    T9_CHECK_EQ(ctx, explicitPaths.dataHome(), root + QStringLiteral("/data"));
    T9_CHECK_EQ(ctx, explicitPaths.cacheHome(), root + QStringLiteral("/cache"));
    T9_CHECK_EQ(ctx, explicitPaths.stateHome(), root + QStringLiteral("/state"));
    T9_CHECK_EQ(ctx, explicitPaths.configDir(QStringLiteral("fcitx5")), root + QStringLiteral("/cfg/fcitx5"));
    T9_CHECK_EQ(ctx, explicitPaths.dataDir(QStringLiteral("fcitx5")), root + QStringLiteral("/data/fcitx5"));
    T9_CHECK_EQ(ctx, explicitPaths.configDir(QString()), QString());
    T9_CHECK_EQ(ctx, explicitPaths.dataDir(QString()), QString());
    T9_CHECK_EQ(ctx, explicitPaths.transactionsDir(), root + QStringLiteral("/state/t9linux/transactions"));
    T9_CHECK_EQ(ctx, explicitPaths.onboardConfigDir(), root + QStringLiteral("/cfg/onboard"));

    // 2. fcitx5 / fcitx4 用户目录与 profile 路径均为抽象，不含硬编码选择。
    T9_CHECK_EQ(ctx, explicitPaths.rimeUserDir(FcitxFramework::Fcitx5), root + QStringLiteral("/data/fcitx5/rime"));
    T9_CHECK_EQ(ctx, explicitPaths.rimeUserDir(FcitxFramework::Fcitx4), root + QStringLiteral("/cfg/fcitx/rime"));
    T9_CHECK_EQ(ctx, explicitPaths.rimeUserDir(FcitxFramework::Unknown), QString());
    T9_CHECK_EQ(ctx, explicitPaths.fcitxConfigDir(FcitxFramework::Fcitx5), root + QStringLiteral("/cfg/fcitx5"));
    T9_CHECK_EQ(ctx, explicitPaths.fcitxConfigDir(FcitxFramework::Fcitx4), root + QStringLiteral("/cfg/fcitx"));
    T9_CHECK_EQ(ctx, explicitPaths.fcitxConfigDir(FcitxFramework::Unknown), QString());
    T9_CHECK_EQ(ctx, explicitPaths.fcitxProfilePath(FcitxFramework::Fcitx5), root + QStringLiteral("/cfg/fcitx5/profile"));
    T9_CHECK_EQ(ctx, explicitPaths.fcitxProfilePath(FcitxFramework::Fcitx4), root + QStringLiteral("/cfg/fcitx/profile"));
    T9_CHECK_EQ(ctx, explicitPaths.fcitxProfilePath(FcitxFramework::Unknown), QString());

    // 3. 未设置或相对路径的 XDG 变量回退到 HOME 约定。
    QProcessEnvironment fallback;
    fallback.insert(QStringLiteral("HOME"), root + QStringLiteral("/home"));
    fallback.insert(QStringLiteral("XDG_CONFIG_HOME"), QStringLiteral("relative/cfg"));
    fallback.insert(QStringLiteral("XDG_DATA_HOME"), QString());
    fallback.insert(QStringLiteral("XDG_STATE_HOME"), QStringLiteral("rel-state"));
    XdgPaths fallbackPaths(fallback);
    T9_CHECK_EQ(ctx, fallbackPaths.configHome(), root + QStringLiteral("/home/.config"));
    T9_CHECK_EQ(ctx, fallbackPaths.dataHome(), root + QStringLiteral("/home/.local/share"));
    T9_CHECK_EQ(ctx, fallbackPaths.cacheHome(), root + QStringLiteral("/home/.cache"));
    T9_CHECK_EQ(ctx, fallbackPaths.stateHome(), root + QStringLiteral("/home/.local/state"));
    T9_CHECK_EQ(ctx, fallbackPaths.rimeUserDir(FcitxFramework::Fcitx5),
                root + QStringLiteral("/home/.local/share/fcitx5/rime"));
    T9_CHECK_EQ(ctx, fallbackPaths.rimeUserDir(FcitxFramework::Fcitx4),
                root + QStringLiteral("/home/.config/fcitx/rime"));
    T9_CHECK_EQ(ctx, fallbackPaths.transactionsDir(),
                root + QStringLiteral("/home/.local/state/t9linux/transactions"));

    // 4. 完全无 HOME/XDG：路径为空而不是相对路径。
    QProcessEnvironment empty;
    XdgPaths emptyPaths(empty);
    T9_CHECK_EQ(ctx, emptyPaths.home(), QString());
    T9_CHECK_EQ(ctx, emptyPaths.configHome(), QString());
    T9_CHECK_EQ(ctx, emptyPaths.dataHome(), QString());
    T9_CHECK_EQ(ctx, emptyPaths.transactionsDir(), QString());
    T9_CHECK_EQ(ctx, emptyPaths.rimeUserDir(FcitxFramework::Fcitx5), QString());
    T9_CHECK_EQ(ctx, emptyPaths.configDir(QStringLiteral("fcitx5")), QString());
    T9_CHECK_EQ(ctx, emptyPaths.dataDirs(),
                (QStringList{QStringLiteral("/usr/local/share"), QStringLiteral("/usr/share")}));

    // 5. sysroot 映射：仅 /usr /etc /var /lib* /bin /sbin /opt 前缀被重定位。
    const QString sysroot = root + QStringLiteral("/sysroot");
    QProcessEnvironment sysEnv = baseEnv(root, sysroot);
    XdgPaths sysPaths(sysEnv);
    T9_CHECK_EQ(ctx, sysPaths.systemRoot(), sysroot);
    T9_CHECK_EQ(ctx, sysPaths.resolveSystemPath(QStringLiteral("/usr/share/rime-data")),
                sysroot + QStringLiteral("/usr/share/rime-data"));
    T9_CHECK_EQ(ctx, sysPaths.resolveSystemPath(QStringLiteral("/etc/fcitx5/profile")),
                sysroot + QStringLiteral("/etc/fcitx5/profile"));
    T9_CHECK_EQ(ctx, sysPaths.resolveSystemPath(QStringLiteral("/opt/rime")),
                sysroot + QStringLiteral("/opt/rime"));
    T9_CHECK_EQ(ctx, sysPaths.resolveSystemPath(QStringLiteral("/home/u/rime")),
                QStringLiteral("/home/u/rime"));
    T9_CHECK_EQ(ctx, sysPaths.resolveSystemPath(sysroot + QStringLiteral("/usr/share/rime-data")),
                sysroot + QStringLiteral("/usr/share/rime-data"));
    T9_CHECK_EQ(ctx, sysPaths.resolveSystemPath(QStringLiteral("relative/path")),
                QStringLiteral("relative/path"));
    T9_CHECK_EQ(ctx, explicitPaths.systemRoot(), QString());
    T9_CHECK_EQ(ctx, explicitPaths.resolveSystemPath(QStringLiteral("/usr/share/rime-data")),
                QStringLiteral("/usr/share/rime-data"));

    // 相对 T9_SYSROOT 被忽略。
    QProcessEnvironment badSys = baseEnv(root);
    badSys.insert(QStringLiteral("T9_SYSROOT"), QStringLiteral("relative/root"));
    T9_CHECK_EQ(ctx, XdgPaths(badSys).systemRoot(), QString());

    // 6. XDG_DATA_DIRS：默认值、显式值过滤（相对路径、空项、重复）。
    T9_CHECK_EQ(ctx, fallbackPaths.dataDirs(),
                (QStringList{QStringLiteral("/usr/local/share"), QStringLiteral("/usr/share")}));
    QProcessEnvironment dirsEnv = baseEnv(root, sysroot);
    dirsEnv.insert(QStringLiteral("XDG_DATA_DIRS"),
                   QStringLiteral("/usr/local/share:relative:/usr/share/:/usr/local/share::/opt/share"));
    const XdgPaths dirsPaths(dirsEnv);
    const QStringList expectedDirs{
        sysroot + QStringLiteral("/usr/local/share"),
        sysroot + QStringLiteral("/usr/share"),
        sysroot + QStringLiteral("/opt/share"),
    };
    T9_CHECK_EQ(ctx, dirsPaths.dataDirs(), expectedDirs);
    T9_CHECK_EQ(ctx, dirsPaths.rimeSharedDataDirs(),
                (QStringList{
                    sysroot + QStringLiteral("/usr/local/share/rime-data"),
                    sysroot + QStringLiteral("/usr/share/rime-data"),
                    sysroot + QStringLiteral("/opt/share/rime-data"),
                }));
    T9_CHECK_EQ(ctx, dirsPaths.onboardLayoutDirs(),
                (QStringList{
                    sysroot + QStringLiteral("/usr/local/share/onboard/layouts"),
                    sysroot + QStringLiteral("/usr/share/onboard/layouts"),
                    sysroot + QStringLiteral("/opt/share/onboard/layouts"),
                }));
    T9_CHECK_EQ(ctx, fallbackPaths.rimeSharedDataDirs(),
                (QStringList{QStringLiteral("/usr/local/share/rime-data"),
                             QStringLiteral("/usr/share/rime-data")}));
    T9_CHECK_EQ(ctx, fallbackPaths.onboardLayoutDirs(),
                (QStringList{QStringLiteral("/usr/local/share/onboard/layouts"),
                             QStringLiteral("/usr/share/onboard/layouts")}));

    // 7. fcitx 框架标识/显示名解析。
    T9_CHECK_EQ(ctx, fcitxFrameworkId(FcitxFramework::Fcitx5), QStringLiteral("fcitx5"));
    T9_CHECK_EQ(ctx, fcitxFrameworkId(FcitxFramework::Fcitx4), QStringLiteral("fcitx4"));
    T9_CHECK_EQ(ctx, fcitxFrameworkId(FcitxFramework::Unknown), QStringLiteral("unknown"));
    T9_CHECK(ctx, fcitxFrameworkFromId(QStringLiteral("Fcitx5")) == FcitxFramework::Fcitx5);
    T9_CHECK(ctx, fcitxFrameworkFromId(QStringLiteral("5")) == FcitxFramework::Fcitx5);
    T9_CHECK(ctx, fcitxFrameworkFromId(QStringLiteral("fcitx4")) == FcitxFramework::Fcitx4);
    T9_CHECK(ctx, fcitxFrameworkFromId(QStringLiteral("4")) == FcitxFramework::Fcitx4);
    T9_CHECK(ctx, fcitxFrameworkFromId(QStringLiteral("ibus")) == FcitxFramework::Unknown);
    T9_CHECK(ctx, fcitxFrameworkFromId(QString()) == FcitxFramework::Unknown);
    T9_CHECK_EQ(ctx, fcitxFrameworkDisplayName(FcitxFramework::Fcitx5), QStringLiteral("Fcitx 5"));
    T9_CHECK_EQ(ctx, fcitxFrameworkDisplayName(FcitxFramework::Fcitx4), QStringLiteral("Fcitx 4"));

    return finish(ctx, "tst_xdg_paths");
}
