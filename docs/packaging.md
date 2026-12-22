# Debian 打包与 /opt/apps 标准布局

本文说明小白 T9 输入法（for Linux）的 Debian 包布局、构建方式与验证口径。包名与 AppID
统一为 `cn.org.huansoft.xiaobai-t9-ime`，版本由 `debian/changelog`、`linux/CMakeLists.txt`
与 `linux/include/t9linux/version.h` 同步维护（当前 Debian 包版本 `0.1.0.0~alpha2-1`，
CMake 数值基 `0.1.0.0`，运行时版本 `0.1.0.0~alpha2`；`~alpha2` 为 Debian 预发布后缀，
`-1` 为 Debian 修订号）。

## 1. 安装布局

安装前缀为 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/`，与 UOS 应用规范一致：

| 路径 | 内容与说明 |
| --- | --- |
| `entries/applications/cn.org.huansoft.xiaobai-t9-ime.installer.desktop` | 安装器桌面入口；`Exec=/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/t9-installer` 为绝对路径 |
| `entries/applications/cn.org.huansoft.xiaobai-t9-ime.settings.desktop` | 控制中心桌面入口；`Exec=/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/t9-settings` 为绝对路径 |
| `entries/applications/cn.org.huansoft.xiaobai-t9-ime.keyboard.desktop` | 软键盘桌面入口；`Exec=/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/t9-onboard --layout xiaobai-t9 --size 380x413` 为绝对路径，启动软键盘包装器（无用户背景或背景不可用时回退系统 `onboard`） |
| `entries/icons/hicolor/scalable/apps/cn.org.huansoft.xiaobai-t9-ime.{installer,settings,keyboard}.svg` | 三个桌面入口对应的 `Icon=` 图标，文件名与 `Icon=` 值一致 |
| `files/bin/t9-installer`、`files/bin/t9-settings`、`files/bin/t9-onboard` | 安装器、控制中心与软键盘启动包装器（均 0755；`t9-onboard` 为 Python 3 脚本，不包含 Onboard 本体） |
| `files/lib/libt9linux.a`、`files/lib/cmake/t9linux/`、`files/include/t9linux/` | 公共核心静态库、CMake 包配置与公共头文件 |
| `files/share/t9linux/scheme/`、`files/share/t9linux/onboard/` | Rime 方案负载与 Onboard 用户布局（由安装器复制到用户 XDG 目录） |
| `files/share/t9linux/i18n/` | 编译后的 `zh_CN`/`en_US` Qt 翻译（4 个 `.qm`） |
| `files/share/applications/`、`files/share/icons/hicolor/scalable/apps/` | CMake 通用安装树副本（XDG 前缀安装用；三个桌面入口分别保持相对 `Exec=t9-installer`、`Exec=t9-settings`、`Exec=t9-onboard --layout xiaobai-t9 --size 380x413`，不改变 `tst_install_tree` 的安装语义） |
| `debian/links` | 由 debhelper `dh_link` 安装的 6 个符号链接：`entries/applications` 下 3 个 `.desktop` → `/usr/share/applications/`，`entries/icons/hicolor/scalable/apps` 下 3 个 SVG → `/usr/share/icons/hicolor/scalable/apps/`；Deepin 25/UOS 20 启动台从标准 XDG 目录枚举入口与图标 |

`entries/` 由 `linux/scripts/stage-apps-layout.sh` 在 `debian/rules` 的
`override_dh_auto_install` 阶段生成：脚本读取 `files/` 下的可执行文件、图标与桌面入口，
只写入 `<app-root>/entries/`；三个入口的 `Exec=` 均改写为指向 `/opt/apps/<appid>/files/bin/`
下实际可执行文件的绝对路径：安装器 `t9-installer`、控制中心 `t9-settings`、软键盘
`t9-onboard --layout xiaobai-t9 --size 380x413`。脚本同时接受 CMake 安装出的相对 `Exec=`
与已改写的绝对 `Exec=`（保证幂等），要求 `files/bin/` 下三个程序均存在且可执行，
并校验三个入口的 `Icon=`、`X-Deepin-AppID=` 与文件权限（桌面入口与图标 0644，目录 0755）；
`files/share/` 下的 XDG 副本保持相对 `Exec=` 原样。脚本幂等，可重复执行；缺少可执行文件
（含 `t9-onboard`）、图标或桌面入口、AppID 不一致或 `Exec=` 非预期值时直接失败且不创建 `entries/`。
包内 6 个 `/usr/share` 软链由 `debian/links` 与 `dh_link` 生成，指向
`/opt/apps/<appid>/entries/` 的桌面入口与图标。仅把入口放在
`/opt/apps/<appid>/entries/applications/` 不会被 Deepin 25/UOS 20 启动台枚举；alpha2 通过
上述链接修复 alpha1 缺链接导致启动台不显示三个入口的问题。

## 2. 构建 .deb

构建依赖（`debian/control` 的 `Build-Depends`）：

- `debhelper-compat (= 13)`、`cmake (>= 3.16)`
- `qt6-base-dev | qtbase5-dev`、`qt6-l10n-tools | qttools5-dev-tools`
- `libdtk6core-dev | libdtkcore-dev`、`libdtk6widget-dev | libdtkwidget-dev`

`debian/rules` 显式指定顶层源码子目录 `linux/` 与构建目录 `debian/build/`（顶层仓库没有
CMakeLists.txt），通过 `dh_auto_configure --buildsystem=cmake --sourcedirectory=linux
--builddirectory=$(CURDIR)/debian/build` 继承 `dpkg-buildflags` 的 hardening 编译参数；
`dh_strip --no-automatic-dbgsym` 剥离二进制，`override_dh_dwz` 为空操作以避免在主包中附带
`/usr/lib/debug/.dwz` 调试文件；`lrelease` 依次探测
`/usr/lib/qt6/bin/lrelease`、`/usr/lib/qt5/bin/lrelease`、`/usr/bin/lrelease` 与 PATH 中的
候选命令，并实际执行 `-version` 确认可用后传给 `T9_LRELEASE_EXECUTABLE`。

构建产物（`.deb`、`.changes`、`.buildinfo`）与临时文件只允许写入项目 `.tmp/`，不得提交。
推荐先从工作树生成快照再打包（`dpkg-buildpackage` 会把产物写到源码目录的上一级）：

```bash
repo=$PWD
rm -rf "$repo/.tmp/deb" && mkdir -p "$repo/.tmp/deb/src"
tar -C "$repo" --exclude=./.git --exclude=./.tmp --exclude=./.agent-teams \
    --exclude='./linux/build*' -cf - . | tar -C "$repo/.tmp/deb/src" -xf -
cd "$repo/.tmp/deb/src"
dpkg-buildpackage -b -us -uc
ls -l "$repo/.tmp/deb"/*.deb
```

沙箱/受限环境的补充说明：本机宿主 Deepin 25 的 `/usr/bin/dpkg` 是指向
`/usr/libexec/deepin-immutable-ctl/immutable-adapter.sh` 的符号链接；在以
`.tmp/toolchain/bin/t9-sh` 进入 chroot 后需设置 `IMMUTABLE_DISABLE_REMOUNT=true`
（适配器会直接调用 `/usr/bin/dpkg.real`），并优先使用
`.tmp/toolchain/bin/t9-sh -c '...'` 构建。真实 UOS 20 / Deepin 主机无需该变量。

## 3. 运行时依赖与边界

- `Depends` 仅包含 `${shlibs:Depends}, ${misc:Depends}`，由 `dh_shlibdeps` 根据实际链接的
  Qt / DTK 动态库生成。
- `Recommends` 列出外部输入法运行时与数据，并按 Debian / UOS 20 的真实包名写成
  `Debian 包 | UOS 20 备选包`：`fcitx5-rime | fcitx-rime`、`librime1`、`librime-bin`、
  `librime-plugin-lua`、`rime-prelude | librime-data`、`rime-data-stroke | librime-data-stroke`、
  `rime-essay | librime-data`、`libopencc-data | libopencc2-data`、`onboard`。这些依赖由
  系统包管理器提供，安装器仅在用户明确确认后调用系统包管理器补齐缺失项。
- 备选语义：APT 在备选中按顺序选择第一个可用候选，因此 Debian 仍选择前半的原包名；UOS 20
  默认源无 `fcitx5-rime`、`rime-prelude`、`rime-essay`、`rime-data-stroke` 与
  `libopencc-data`，会分别回退到已在 UOS 20（eagle/main）探测记录中确认存在的
  `fcitx-rime`、`librime-data`、`librime-data-stroke` 与 `libopencc2-data`。第二备选只使用
  真实包名，不虚构 UOS 包名。`librime-plugin-lua` 保留为 Debian 的可选推荐；UOS 20 默认源
  没有该包，因此没有第二备选、不提供虚构包名，也不会在 UOS 上被安装；需要 Lua 组件的
  UOS 用户须自行安装与系统 librime 匹配的插件，本项目不编译、不打包也不分发 Rime 引擎或插件。
- UOS 20 默认软件源提供的是 fcitx4 栈（`fcitx`、`fcitx-rime`、`librime1`/`librime-bin`、
  `librime-data`/`librime-data-stroke`、`libopencc2-data`、`onboard`），不提供
  `librime-plugin-octagram` 与上述 Debian 专有包名。运行期安装器与控制中心诊断按发行版把
  缺失项映射到上述 UOS 真实包名，不把 UOS 不可用的 Lua/octagram 插件或 fcitx5 写进安装
  命令，与 `Recommends` 的备选语义一致。
- 本包不包含、不编译也不分发 Rime 引擎、fcitx 插件或 Onboard 本体，不写入
  `/usr/share/rime-data` 等共享目录；安装器与控制中心运行期只写用户 XDG 目录。
- 三个桌面入口分别对应安装生命周期（`t9-installer`）、日常使用/个性化（`t9-settings`）
  与软键盘启动（`t9-onboard --layout xiaobai-t9 --size 380x413`）。`t9-onboard` 是软键盘
  启动包装器而非第三个常驻程序：无用户背景或背景不可用时原样透传参数并 `exec` 系统
  `onboard`；用户通过控制中心设置背景后，包装器从 `$XDG_CONFIG_HOME/t9linux/onboard-background.png`
  （缺省 `$HOME/.config/t9linux/onboard-background.png`）读取该用户文件，在 Onboard 布局
  视图上绘制圆角裁剪、等比覆盖的背景并重绘边框，不修改系统 Onboard 文件，也不写入共享目录。
  背景路径仅对经 T9 入口（`t9-onboard`）启动的 Onboard 生效，且只接受不超过 2 MiB、任一边
  不超过 4096 px 的常规 PNG 文件（拒绝符号链接）；控制中心修改背景后需重启 Onboard 生效。
  背景解码依赖 `onboard` 及其 Python 3/GdkPixbuf/cairo 运行时，缺失或文件不合法时仅告警并
  回退无背景启动；托盘并入控制中心，不新增第三个项目程序。

## 4. 验证

- 包布局与元数据单元测试：`tst_package_layout`（随 CTest 运行，检查 `debian/` 元数据、
  `debian/install` 两行映射、`debian/links` 6 组源码→安装软链（3 个 `.desktop` 到
  `/usr/share/applications/`、3 个 SVG 到 `/usr/share/icons/hicolor/scalable/apps/`）与
  alpha2 版本串、`debian/rules` 的构建/安装/清理规则、脚本拒绝错误输入、
  entries 三个入口的绝对 `Exec`（含软键盘绝对路径与参数）、`files/share/` 相对 `Exec` 保留、
  缺少 `t9-onboard` 或软键盘 `Exec` 偏离预期时拒绝、图标/权限、幂等与 `files/` 原样保留；
  并核对 `Recommends` 的完整条目与顺序：Debian 原包名在前、UOS 20 真实备选在后，
  `librime-plugin-lua` 保留且不虚构备选）。
- 软键盘包装器测试：`tst_onboard_wrapper`（`linux/tests/tst_onboard_wrapper.py`，104 checks；
  覆盖无背景透传、背景路径与 PNG 校验、圆角/等比覆盖绘制与边框重绘、自递归跳过、Onboard
  导入失败回退及用户目录写入边界）；`tst_onboard_adapter`（80 checks；覆盖 `t9-onboard`
  优先与 `appDir`/`appDir/../bin`/`PATH` 查找顺序）。`tst_install_tree`（123 checks）核验
  CMake 安装出 `files/bin/t9-onboard`（0755）与三入口相对 `Exec=`。
- 构建后核验：

```bash
dpkg-deb -I .tmp/deb/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha2-1_amd64.deb
dpkg-deb -c .tmp/deb/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha2-1_amd64.deb
rm -rf .tmp/deb/extract && mkdir -p .tmp/deb/extract
dpkg-deb -x .tmp/deb/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha2-1_amd64.deb .tmp/deb/extract
desktop-file-validate \
  .tmp/deb/extract/opt/apps/cn.org.huansoft.xiaobai-t9-ime/entries/applications/*.desktop
```

核验内容包括：包名/版本/架构/Depends 与 Recommends、`/opt/apps/<appid>/{entries,files}`
树、三个可执行文件（`t9-installer`、`t9-settings`、`t9-onboard`）为 0755、三个桌面入口的
`Exec=` 均为绝对路径并指向包内实际文件（软键盘为
`/opt/apps/<appid>/files/bin/t9-onboard --layout xiaobai-t9 --size 380x413`）、
`files/share/applications/` 保持相对 `Exec=`、`Icon=` 与 `entries/icons/hicolor/scalable/apps/`
中三个图标一一对应、
`/usr/share/applications/` 下 3 个 `.desktop` 与 `/usr/share/icons/hicolor/scalable/apps/` 下
3 个 SVG 均为指向 `/opt/apps/<appid>/entries/` 对应文件的符号链接（`md5sums` 只校验实体文件）、
`share/t9linux/{scheme,onboard,i18n}` 与静态库/头文件/CMake 配置齐全、`debian/` 构建中间产物
未进入仓库。t16 复验对 `entries/applications/` 与 `files/share/applications/` 共 6 份 desktop
均执行 `desktop-file-validate`（全部退出 0），并核验 6 个包内 SVG 与 3 个源码 SVG 的 XML 解析。

## 5. 核验记录（2026-12-22）

- 主树快照构建（`.tmp/t6-deb-final2`，命令同上）：`dpkg-buildpackage -b -us -uc` 退出 0，
  产物 `cn.org.huansoft.xiaobai-t9-ime_0.1.0-1_amd64.deb`（10,840,100 字节，
  `Installed-Size: 34028` KB，11M）。`dpkg-deb -I`：`Package: cn.org.huansoft.xiaobai-t9-ime`、
  `Version: 0.1.0-1`、`Architecture: amd64`；`Depends` 为
  `libc6 (>= 2.34), libdtk6core (>= 6.7.52), libdtk6widget (>= 6.7.52), libgcc-s1 (>= 3.0),
  libqt6core6 (>= 6.8.0), libqt6dbus6 (>= 6.1.2), libqt6gui6 (>= 6.1.2), libqt6widgets6 (>= 6.1.2),
  libstdc++6 (>= 5)`，`Recommends` 列出外部 fcitx5-rime/librime/onboard 等 9 项。
- 解包核验（`.tmp/t6-deb-final2/extract`）：`md5sums` 63/63 通过；两个 `entries/applications/*.desktop`
  经 `desktop-file-validate` 退出 0（仅提示 `Settings;Utility;` 有两个主分类）；
  `Exec=` 指向包内 `files/bin/t9-installer` 与 `files/bin/t9-settings`（均存在且 0755），
  `Icon=` 与 `entries/icons/hicolor/scalable/apps/` 中两个 SVG 一一对应；应用根下共 61 个文件：
  `scheme` 24、`onboard` 2、`i18n` 4、`include/t9linux` 16、`entries/applications` 2、
  `files/share/applications` 2，另有静态库、CMake 配置与 SVG 图标；常规文件 0644（两个可执行
  文件 0755），目录 0755，无 setuid/setgid 文件；ELF 二进制为 stripped。
- 包内除 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/` 外仅有
  `/usr/share/doc/cn.org.huansoft.xiaobai-t9-ime/{changelog.Debian.gz,copyright}`，无
  `/usr/lib/debug`、`/usr/share/rime-data`、`/etc` 或构建中间产物。
- 从解包目录运行：`t9-installer --version` 输出 `t9-installer 0.1.0（Qt 6 / DTK 6 (6.7.52)）`，
  `t9-settings --version` 输出 `t9-settings 0.1.0`，两者 `--help` 均退出 0；隔离 XDG 的
  `QT_QPA_PLATFORM=offscreen timeout 5` 直接启动两个 GUI 均保持运行至超时（退出 124，仅出现
  由测试 chroot 缺少 DConfig 文件导致的 `dtk.dsg.config` 提示）。
- 构建依赖检查：`dpkg-checkbuilddeps` 输出 `builddeps-ok`；布局单元测试
  `ctest -R '^tst_package_layout$'` 通过（108 checks，`.tmp/t6-build`）。本机未安装 `lintian`，
  未做 lintian 检查。
- t12 三入口回归（2026-12-22，`.tmp/t12-deb` 与 `.tmp/t12-build`）：新增软键盘
  `.keyboard.desktop`/`.keyboard.svg` 后重新打包，产物 `cn.org.huansoft.xiaobai-t9-ime_0.1.0-1_amd64.deb`
  为 10,838,712 字节（`Installed-Size: 34038` KB），`md5sums` 67/67 通过；应用根共 65 个文件、
  25 个目录：`entries/applications/` 3 个 `.desktop`（installer/settings/keyboard）、
  `entries/icons/hicolor/scalable/apps/` 3 个 SVG、`files/share/applications/` 3 个、`files/share/icons/...` 3 个；
  `installer`/`settings` 的 `Exec=` 仍为 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/t9-{installer,settings}`，
  `keyboard` 原样保留 `Exec=onboard --layout xiaobai-t9 --size 380x413`（不指向 `/opt/apps` 下
  二进制），三个 `Icon=` 与 `entries/icons/` 图标一一对应；`files/share/` 副本保持 `t9-*` 与系统
  `onboard` 原样。包内仅 `/opt/apps/<appid>/` 与 `/usr/share/doc/<appid>/`，无 `/usr/share/rime-data`、
  `/etc`、`/usr/lib/debug` 或 `files/bin/t9-keyboard`。三个桌面入口经 `desktop-file-validate`
  均退出 0（installer/settings 仅有 `Settings;Utility;` 多主分类提示，keyboard 无提示）。
  权限：仅 `files/bin/t9-installer`、`files/bin/t9-settings` 为 0755，其余常规文件 0644，
  目录 0755，无 setuid/setgid。
- t12 测试记录：`.tmp/t12-build`（Qt 6.8.0/DTK 6.7.52）中 `tst_package_layout` 137 checks、
  `tst_i18n` 104 checks、`tst_install_tree` 120 checks 均 PASS；全量 CTest 19 项中 18 项通过，
  `tst_installer_core` 2/302 失败（`tst_installer_core.cpp:426-427`，chroot 内 uid 0 使 root
  忽略只读目录权限的既有环境限制，与三入口改动无关）；未修改宿主 `/usr/share`。
- t15 包装器回归（2026-12-22，`.tmp/t15-deb` 与 `.tmp/t15-build`）：新增 `linux/scripts/t9-onboard`
  与 CMake 安装规则（`install(PROGRAMS scripts/t9-onboard DESTINATION ${CMAKE_INSTALL_BINDIR})`），
  `debian/rules` 经 `override_dh_auto_install` 安装到 `files/bin/t9-onboard`；快照重新执行
  `dpkg-buildpackage -b -us -uc` 退出 0，产物
  `cn.org.huansoft.xiaobai-t9-ime_0.1.0-1_amd64.deb` 为 11,155,172 字节
  （`Installed-Size: 35134` KB，SHA-256
  `e3183059c9ed5bf9746fa23f51d8f9d4a0befaf3e0086c44970577f2553d2fe5`），`md5sums` 68/68 通过。
  应用根共 66 个文件、26 个目录：`entries/applications/` 3 个 `.desktop`、
  `entries/icons/hicolor/scalable/apps/` 3 个 SVG、`files/share/applications/` 3 个、
  `files/share/icons/...` 3 个；`entries/` 三个入口 `Exec=` 分别为
  `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/t9-installer`、
  `.../t9-settings` 与 `.../t9-onboard --layout xiaobai-t9 --size 380x413`；
  `files/share/` 副本保持相对 `Exec=t9-installer`、`Exec=t9-settings`、
  `Exec=t9-onboard --layout xiaobai-t9 --size 380x413`。`files/bin/` 三个程序
  （`t9-installer`、`t9-settings`、`t9-onboard`）为 0755，其余常规文件 0644、目录 0755，
  无 setuid/setgid、无 `/usr/share/rime-data`、`/etc`、`/usr/lib/debug` 或 `t9-keyboard`；
  包外仅 `/usr/share/doc/<appid>/{changelog.Debian.gz,copyright}`。三个桌面入口经
  `desktop-file-validate` 均退出 0（installer/settings 仅有 `Settings;Utility;` 多主分类提示，
  keyboard 无提示）。解包目录中包装器在隔离 XDG 下冒烟启动，无背景时正确回退并透传
  `--layout xiaobai-t9 --size 380x413`。
- t15 测试记录：`tst_onboard_wrapper` 104 checks、`tst_onboard_adapter` 80 checks、
  `tst_package_layout` 151 checks、`tst_i18n` 105 checks、`tst_install_tree` 123 checks、
  `tst_onboard_layout` 1107 checks 全部 PASS；全量 CTest 26 项中 25 项通过，
  `tst_installer_core` 2/302 失败（`tst_installer_core.cpp:426-427`，同为 chroot 内 uid 0
  忽略只读目录权限的既有环境限制）；未修改宿主 `/usr/share` 或共享 Rime 数据。
- t16 最终集成重打包（2026-12-22，`.tmp/t16-deb`）：在 t8 + t13/t14/t15 全部交付后的工作树快照
  （`.tmp/t16-deb/src`，排除 `.tmp`/`.git`/`.agent-teams`）重新执行
  `IMMUTABLE_DISABLE_REMOUNT=true dpkg-buildpackage -b -us -uc`，退出 0（日志
  `.tmp/t16-deb-build.log`）。最终产物 `cn.org.huansoft.xiaobai-t9-ime_0.1.0-1_amd64.deb`
  为 11,155,600 字节（`Installed-Size: 35134` KB，SHA-256
  `c03bc31de49a38516f0cd62af1e471b8b1613cccf28784e60481031f3bbe9ecb`）；解包后
  `md5sums` 68/68 通过，应用根 66 个文件、26 个目录，`entries/applications` 3 个 `.desktop`、
  `entries/icons/hicolor/scalable/apps` 3 个 SVG、`files/share/applications` 3 个、
  `files/share/icons/...` 3 个；`entries/` 的 `Exec=` 为
  `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/t9-installer`、`.../t9-settings`、
  `.../t9-onboard --layout xiaobai-t9 --size 380x413`；`files/bin/` 三个程序均为 0755
  （`t9-onboard` 16,455 字节）；`files/share/` 副本保持相对 `Exec=`；无 setuid/setgid、
  无 `/usr/share/rime-data`、`/etc`、`/usr/lib/debug` 或 `t9-keyboard`。与 t15 首建相比，
  仅 `files/bin/t9-settings` 与其两份 `.qm` 更新为最终翻译/关于页产物，其余文件哈希一致。
  `entries` 与 `files/share` 共 6 份 desktop 经 `desktop-file-validate` 全部退出 0
  （installer/settings 仅有 `Settings;Utility;` 多主分类提示，keyboard 无提示）；6 个包内 SVG
  与 3 个源码 SVG XML 解析通过；解包目录中 `t9-installer --version` 输出
  `t9-installer 0.1.0（Qt 6 / DTK 6 (6.7.52)）`、`t9-settings --version` 输出 `t9-settings 0.1.0`
  （offscreen，伴随 dtk.dsg.config 提示）；`t9-onboard` 在隔离 XDG、PATH 前置假 `onboard`
  时输出 `FAKE-ONBOARD --layout xiaobai-t9 --size 380x413` 并退出 0。t16 的干净构建与全量
  CTest 见 [`docs/verification.md`](verification.md) §10；t16 未改动 UOS 工作树，也未执行
  git 写操作。随后的 t9 在 UOS 20 独立工作树（`master-uos-v20`）完成最终同步、全量构建与
  26 项 CTest（t9 收尾 6428 checks；t19 同步 F1/F3 后 6506 checks），但 UOS 上未构建
  `.deb`、未执行真实安装/卸载；全程未执行 `git commit`/`push`/`merge`，两个分支均保持开放
  （见 [`docs/verification.md`](verification.md) §10.2–§10.3）。
- F3 依赖修复与同步复验（2026-12-22 t18 主树；2026-12-23 t19 UOS）：主树 `debian/control`
  的 `Recommends` 改为 Debian 原包名在前、UOS 20 已确认备选在后（`rime-prelude | librime-data`、
  `rime-data-stroke | librime-data-stroke`、`rime-essay | librime-data`、
  `libopencc-data | libopencc2-data`），`librime-plugin-lua` 仅保留 Debian 可选推荐，详见 §3。
  `tst_package_layout` 增补 `Recommends` 字段解析与 9 项顺序断言（151 checks，通过）；
  主树重建快照 `dpkg-buildpackage -b -us -uc` 退出 0，产物
  `cn.org.huansoft.xiaobai-t9-ime_0.1.0-1_amd64.deb` 为 11,156,252 字节（SHA-256
  `60ab9c286e04373aeecb917f534fecc9dd0dea1382d0dca8d829d144be963f38`），`dpkg-deb -f`
  的 `Recommends` 正确输出备选字段，`md5sums` 68/68 通过，6 份 desktop 经
  `desktop-file-validate` 均退出 0（installer/settings 仅有多主分类提示，keyboard 无提示）；
  `dpkg-checkbuilddeps` 在 chroot 内退出 0。t19 将 `debian/control` 与
  `tst_package_layout.cpp` 同步到 UOS 工作树，UOS 最终干净构建中 `tst_package_layout`
  151 checks 通过、全量 CTest 26/26（6506 checks）；UOS 上未构建 `.deb`、未执行真实
  安装/卸载（见 [`docs/verification.md`](verification.md) §10.3）。
