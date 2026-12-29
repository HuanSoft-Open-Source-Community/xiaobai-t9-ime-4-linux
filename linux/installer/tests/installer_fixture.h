// SPDX-License-Identifier: GPL-3.0-or-later
// 安装器测试夹具：在 T9_TEST_TMP 下构造完全隔离的 XDG 目录、sysroot 与假命令，
// 不触碰宿主系统，也不依赖宿主机是否安装 fcitx5/rime/onboard。
#pragma once

#include "test_support.h"

#include <QFileInfo>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

namespace t9test {

/// 当前宿主架构对应的 Debian multiarch 三元组（与 environment.cpp 的探测逻辑一致）。
inline QString hostMultiarchTriple()
{
#if defined(__x86_64__)
    return QStringLiteral("x86_64-linux-gnu");
#elif defined(__aarch64__)
    return QStringLiteral("aarch64-linux-gnu");
#elif defined(__i386__)
    return QStringLiteral("i386-linux-gnu");
#elif defined(__arm__)
    return QStringLiteral("arm-linux-gnueabihf");
#elif defined(__loongarch64)
    return QStringLiteral("loongarch64-linux-gnu");
#elif defined(__riscv) && __riscv_xlen == 64
    return QStringLiteral("riscv64-linux-gnu");
#else
    return QStringLiteral("x86_64-linux-gnu");
#endif
}

struct InstallerFixture {
    QString root;
    QString sysroot;
    QString bin;
    QString payload;
    QString onboardResources;
    QString dataHome;
    QString configHome;
    QString stateHome;
    QProcessEnvironment env;
};

inline QString sysrootPath(const InstallerFixture &fixture, const QString &absolute)
{
    return fixture.sysroot + absolute;
}

inline void writeFakeRemote(const InstallerFixture &fixture)
{
    writeScript(fixture.bin + "/fcitx5-remote",
                ("if [ \"$1\" = \"-r\" ]; then\n"
                 "  printf '%s\\n' \"$*\" >> " + shellQuote(fixture.root + "/reload.log") + "\n"
                 "  exit 0\n"
                 "fi\n"
                 "if [ \"$1\" = \"-e\" ]; then\n"
                 "  printf '%s\\n' \"$*\" >> " + shellQuote(fixture.root + "/reload.log") + "\n"
                 "  /bin/rm -f " + shellQuote(fixture.root + "/fcitx-running") + "\n"
                 "  exit 0\n"
                 "fi\n"
                 "if [ \"$1\" = \"-n\" ]; then\n"
                 "  echo rime\n"
                 "  exit 0\n"
                 "fi\n"
                 "if [ \"$1\" = \"--check\" ]; then\n"
                 "  [ -f " + shellQuote(fixture.root + "/fcitx-running") + " ] && exit 0\n"
                 "  exit 1\n"
                 "fi\n"
                 "exit 0\n").toUtf8());
}

/// 构造“环境完全就绪”的夹具：fcitx5 + fcitx5-rime、rime_deployer、librime + Lua 插件、
/// Rime 共享数据、OpenCC、onboard、假命令，以及合法的方案源与 Onboard 资源。
inline InstallerFixture makeReadyFixture(const QString &name)
{
    InstallerFixture f;
    f.root = testRoot(name);
    f.sysroot = f.root + "/sysroot";
    f.bin = f.root + "/bin";
    f.payload = f.root + "/payload";
    f.onboardResources = f.root + "/onboard-resources";
    f.dataHome = f.root + "/xdg-data";
    f.configHome = f.root + "/xdg-config";
    f.stateHome = f.root + "/xdg-state";

    // Rime 共享数据与 fcitx5 Rime 插件配置
    writeFile(sysrootPath(f, "/usr/share/rime-data/default.yaml"), "schema_list: []\n");
    writeFile(sysrootPath(f, "/usr/share/rime-data/stroke.dict.yaml"), "name: stroke\n");
    writeFile(sysrootPath(f, "/usr/share/rime-data/essay.txt"), "essay\n");
    writeFile(sysrootPath(f, "/usr/share/fcitx5/addon/rime.conf"), "[Addon]\nName=Rime\n");
    writeFile(sysrootPath(f, "/usr/share/fcitx5/inputmethod/rime.conf"), "[InputMethod]\nName=Rime\n");
    writeFile(sysrootPath(f, "/usr/share/opencc/t2s.json"), "{}\n");
    const QString triple = hostMultiarchTriple();
    writeFile(sysrootPath(f, "/usr/lib/" + triple + "/librime.so.1"), "fake\n");
    writeFile(sysrootPath(f, "/usr/lib/" + triple + "/rime-plugins/librime-lua.so"), "fake\n");

    // 假命令
    writeScript(f.bin + "/rime_deployer",
                ("printf '%s\\n' \"$*\" >> " + shellQuote(f.root + "/deploy.log") + "\n"
                 "echo 'deploy ok'\n"
                 "exit 0\n").toUtf8());
    writeFakeRemote(f);
    writeScript(f.bin + "/fcitx5",
                ("printf '%s\\n' \"$*\" >> " + shellQuote(f.root + "/reload.log") + "\n"
                 "/bin/touch " + shellQuote(f.root + "/fcitx-running") + "\n"
                 "exit 0\n").toUtf8());
    writeScript(f.bin + "/onboard", "exit 0\n");
    writeScript(f.bin + "/gsettings", "exit 0\n");
    writeScript(f.bin + "/pkexec", "echo \"pkexec $*\"\nexit 0\n");
    writeScript(f.bin + "/apt-get", "echo \"apt-get $*\"\nexit 0\n");
    writeScript(f.bin + "/apt", "echo \"apt $*\"\nexit 0\n");
    writeScript(f.bin + "/deepin-deb-installer", "echo \"deepin-deb-installer $*\"\nexit 0\n");

    // 方案源（含 manifest.json 与主方案文件）
    writeFile(f.payload + "/manifest.json",
              "{\n"
              "  \"name\": \"Test T9 Scheme\",\n"
              "  \"version\": \"0.1.0\",\n"
              "  \"schema\": \"xiaobai_simp\",\n"
              "  \"files\": [\n"
              "    \"xiaobai_simp.schema.yaml\",\n"
              "    \"xiaobai_simp.dict.yaml\",\n"
              "    \"default.custom.yaml\"\n"
              "  ]\n"
              "}\n");
    writeFile(f.payload + "/xiaobai_simp.schema.yaml", "schema:\n  schema_id: xiaobai_simp\n");
    writeFile(f.payload + "/xiaobai_simp.dict.yaml", "config_version: '1'\n");
    writeFile(f.payload + "/default.custom.yaml", "patch: {}\n");

    // Onboard 布局资源
    writeFile(f.onboardResources + "/xiaobai-t9.onboard", "<onboard>\n");
    writeFile(f.onboardResources + "/xiaobai-t9.svg", "<svg/>\n");

    f.env = baseEnv(f.root, f.sysroot);
    f.env.insert(QStringLiteral("PATH"), f.bin);
    f.env.insert(QStringLiteral("XDG_DATA_DIRS"), QStringLiteral("/usr/share"));
    return f;
}

/// 将夹具环境应用到当前进程（QProcess 启动的子进程继承当前进程环境）。
inline void applyProcessEnvironment(const QProcessEnvironment &env)
{
    qunsetenv("T9_SYSROOT");
    const QStringList keys = env.keys();
    for (const QString &key : keys) {
        qputenv(key.toLocal8Bit().constData(), env.value(key).toUtf8());
    }
}

} // namespace t9test
