# Debian 打包与 /opt/apps 标准布局

本文说明小白 T9 输入法（for Linux）的 Debian 包布局、构建方式与验证口径。包名与 AppID
统一为 `cn.org.huansoft.xiaobai-t9-ime`，版本由 `debian/changelog`、`linux/CMakeLists.txt`
与 `linux/include/t9linux/version.h` 同步维护。**当前最终 Debian 包版本为 `0.1.0.0~alpha1-3`**
（CMake 数值基 `0.1.0.0`，运行时版本/`version.h`/`--version` 仍为 `0.1.0.0~alpha1`，为既定
设计；`~alpha1` 为 Debian 预发布后缀，`-3` 为 Debian 修订号）。alpha1-3 修复 UOS 20 控制中心把
已由 DDE 拉起的 fcitx4 误判为“未运行”的问题（`fcitx-remote` 退出 0 且输出 `0`/`1`/`2` 均表示
守护进程运行中）；历史 alpha1-2 Rime 部署修复、`0.1.0.0~alpha1-1` 与中间 `0.1.0.0~alpha2-1`
包与记录仅见 §5 历史条目。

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
| `files/lib/t9linux/rime-lua/` | 随包 fcitx4 Rime Lua 运行库（见 §3、§5）：`fcitx-rime.so`、`librime.so.1`（指向 `librime.so.1.4.0` 的符号链接）、`librime.so.1.4.0` 与 `manifest.json`，由 CMake 从 `linux/vendor/rime-lua/` 安装；运行期仅由安装器/`t9-onboard` 部署到用户 `$XDG_CONFIG_HOME/fcitx/lib` 与 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json` |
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
`/opt/apps/<appid>/entries/applications/` 不会被 Deepin 25/UOS 20 启动台枚举；历史 alpha2
曾通过上述链接修复早期 alpha1 缺链接导致启动台不显示三个入口的问题。alpha1-3 保留
`debian/links` 全部 6 条软链（两树 `debian/links` 哈希 `b9142b1c…4046` 未变），两树最终包均实测 6 条 `/usr/share`
软链指向正确（§5）。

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
最终打包规则还通过 `override_dh_shlibdeps`（`dh_shlibdeps -Xlib/t9linux/rime-lua`）与
`override_dh_strip --no-automatic-dbgsym -Xlib/t9linux/rime-lua` 排除随包预编译 Rime Lua
运行库参与 shlibs 依赖与剥离，避免把 UOS 构建的 boost/glog/leveldb 等库名带入 Depends
（§5 最终记录）。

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
  没有该包，因此没有第二备选、不提供虚构包名，也不会在 UOS 上被安装。UOS 20 等 fcitx4
  环境的 Lua 能力由随包 Rime Lua 运行库提供（见下条），不再要求用户自行安装系统插件。
- UOS 20 默认软件源提供的是 fcitx4 栈（`fcitx`、`fcitx-rime`、`librime1`/`librime-bin`、
  `librime-data`/`librime-data-stroke`、`libopencc2-data`、`onboard`），不提供
  `librime-plugin-octagram` 与上述 Debian 专有包名。运行期安装器与控制中心诊断按发行版把
  缺失项映射到上述 UOS 真实包名，不把 UOS 不可用的 octagram 插件或 fcitx5 写进安装
  命令，与 `Recommends` 的备选语义一致。
- 随包 fcitx4 Rime Lua 运行库（`linux/vendor/rime-lua/`，v1.4.0+dfsg1-2+lua5.3.6）：在 UOS 20
  上编译的 librime 1.4.0（含 librime-lua d284336 补丁）、Lua 5.3.6 与 fcitx-rime 0.3.2 产物，
  版本、文件大小与 SHA-256 记录在 `manifest.json`；CMake 安装到 `lib/t9linux/rime-lua/`（deb 内
  `files/lib/t9linux/rime-lua/`）。`RimeRuntime` / 安装器 / `t9-onboard` 仅在 fcitx4 下将其部署到
  当前用户 `$XDG_CONFIG_HOME/fcitx/lib` 与标记 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json`
  （经事务原子提交，拒绝符号链接/非普通文件，已为最新不写入），fcitx5 跳过，不写系统库目录。
- 本包不替换系统 Rime 引擎，不包含 Onboard 本体或 fcitx5 插件，不写入
  `/usr/share/rime-data`、`/usr/share/fcitx` 等共享目录；安装器与控制中心运行期只写用户 XDG
  目录。`t9-onboard` 启动前把随包 Onboard 布局部署到用户 `$XDG_DATA_HOME/onboard/layouts`；
  在 fcitx4 + fcitx-rime 环境还会部署随包 Rime Lua 运行库（新部署且 fcitx4 运行中时重启 fcitx4，失败仅告警）。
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
  当前最终版本串 `0.1.0.0~alpha1-3`（`:358` 包版本断言；`:356` 运行时断言保持 `0.1.0.0~alpha1`；历史 alpha1-1/alpha2 中间口径不再断言）、
  `debian/rules` 的构建/安装/清理规则、脚本拒绝错误输入、
  entries 三个入口的绝对 `Exec`（含软键盘绝对路径与参数）、`files/share/` 相对 `Exec` 保留、
  缺少 `t9-onboard` 或软键盘 `Exec` 偏离预期时拒绝、图标/权限、幂等与 `files/` 原样保留；
  并核对 `Recommends` 的完整条目与顺序：Debian 原包名在前、UOS 20 真实备选在后，
  `librime-plugin-lua` 保留且不虚构备选；以及 `debian/copyright` 的 GPL-3+/GPL-2+/vendor 补丁
  条目与根 `LICENSE` GPLv3 文本（162 checks）。
- 软键盘包装器测试：`tst_onboard_wrapper`（`linux/tests/tst_onboard_wrapper.py`，264 checks；
  覆盖无背景透传、背景路径与 PNG 校验、圆角/等比覆盖绘制与边框重绘、自递归跳过、Onboard
  导入失败回退、用户目录写入边界，以及随包布局自动部署到 `$XDG_DATA_HOME/onboard/layouts`
  的原子替换、符号链接/异常目标拒绝、资源缺失回退与补丁安装 e2e）；`tst_onboard_adapter`
  （80 checks；覆盖 `t9-onboard` 优先与 `appDir`/`appDir/../bin`/`PATH` 查找顺序）；
  `tst_rime_runtime`（84 checks；随包 Rime Lua 运行库校验与用户目录部署）。
  `tst_install_tree`（137 checks）核验 CMake 安装出 `files/bin/t9-onboard`（0755）、三入口相对
  `Exec=` 与 `lib/t9linux/rime-lua/` 运行库文件。
- 构建后核验：

```bash
dpkg-deb -I .tmp/fcitx4-fix/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb
dpkg-deb -c .tmp/fcitx4-fix/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb
rm -rf .tmp/deb/extract && mkdir -p .tmp/deb/extract
dpkg-deb -x .tmp/fcitx4-fix/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb .tmp/deb/extract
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
最终 alpha1-3 包的实际位置与校验结果见 §5。

## 5. 核验记录（2026-12-22 起历史；最终 alpha1-3 记录见末尾条目）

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
  git 写操作。
- F3 依赖修复与复验（2026-12-22，t18，`.tmp/t18-deb`）：`debian/control` 的 `Recommends`
  改为 Debian 原包名在前、UOS 20 已确认备选在后（`rime-prelude | librime-data`、
  `rime-data-stroke | librime-data-stroke`、`rime-essay | librime-data`、
  `libopencc-data | libopencc2-data`），`librime-plugin-lua` 仅保留 Debian 可选推荐，详见 §3。
  `tst_package_layout` 增补 `Recommends` 字段解析与 9 项顺序断言（151 checks，通过）；
  重建快照 `dpkg-buildpackage -b -us -uc` 退出 0，产物
  `cn.org.huansoft.xiaobai-t9-ime_0.1.0-1_amd64.deb` 为 11,156,252 字节（SHA-256
  `60ab9c286e04373aeecb917f534fecc9dd0dea1382d0dca8d829d144be963f38`），`dpkg-deb -f`
  的 `Recommends` 正确输出备选字段，`md5sums` 68/68 通过，6 份 desktop 经
  `desktop-file-validate` 均退出 0（installer/settings 仅有多主分类提示，keyboard 无提示）；
  `dpkg-checkbuilddeps` 在 chroot 内退出 0。未改动 UOS 工作树，未执行 git 写操作。
- 历史中间态（2026-12-23，t11/t7；后被 2026-12-24 最终 alpha1 记录取代）：UOS 20 工作树在 t11 后重建 alpha2 `.deb`
  `cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha2-1_amd64.deb`（远端 `~/t9-uos/`），
  12,068,040 字节，SHA-256 `4728eeb1a7c46271dc18d7d65c081aeb0f4868c0782e7c97f95b671d0594264e`；
  包内新增 `files/lib/t9linux/rime-lua/{fcitx-rime.so,librime.so.1.4.0,librime.so.1,manifest.json}`，
  文件哈希与 `manifest.json` 一致（`.tmp/uos-transfer/final-manifest-check.log`）；`debian/install`
  仍只映射 `entries/*` 与 `files/*`。主树最近 `.deb` 仍是 alpha2 验收包（t18/alpha2 阶段，
  11,155,128 字节，界面重构前，未重打）；两树包均未在真实系统安装/卸载，未做 lintian 检查。
  历史 t4 复核（无新增文案）：主树 settings 709 条 ×2 / installer 394 条 ×2，UOS settings 721 条 ×2 /
  installer 409 条 ×2，均 0 unfinished / 0 obsolete / 0 空翻译，`lrelease` 各生成 4 个 `.qm` 且哈希与 t1 构建一致。
  历史 t17 收尾测试（2026-12-24；最终打包见下条）：主树 28/28 CTest（6885 checks）、UOS 28/28 CTest（7056 checks）；t17 未重建 `.deb`（当时最近主树 `.deb` 仍为 alpha2 阶段 11,155,128 字节、UOS 仍为 t11 的 12,068,040 字节）；历史 t5/t6 的 27 项（6843 / 7014）见 `docs/verification.md` §12；
  `tst_package_layout` 162、`tst_install_tree` 137、`tst_onboard_wrapper` 264、
  `tst_onboard_adapter` 80、`tst_rime_runtime` 84 均通过。未修改宿主 `/usr/share`，未执行 git 写操作。
- **最终 alpha1-3 打包与验收（2026-12-26，t3/t4）**：两树 `debian/changelog` 顶层新增 `0.1.0.0~alpha1-3` 条目（fcitx4 运行状态判定修复；两树 changelog 哈希一致 `f89b5345…1c01`），`tst_package_layout.cpp:358` 包版本断言 alpha1-2→alpha1-3、`:356` 运行时断言保持 alpha1，`version.h` 未动；`debian/rules`（sha256 `e3199935…c94661`）与 `debian/links`（sha256 `b9142b1c…4046`）两树均未改。alpha1-3 双树 CTest **28/28**：Deepin 25 7054 checks（C++ 6790 + wrapper 264，`.tmp/fcitx4-fix/deepin/`）、UOS 20 原机 172.16.83.128 7215 checks（C++ 6951 + wrapper 264，`.tmp/fcitx4-fix/uos/`）。
  - **Deepin 25（Qt6/DTK6，chroot，t4）**：`.tmp/fcitx4-fix/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb`，**12,167,928 字节**，SHA-256 `14dec235093ad7b6df0f3f28d17675150208d822d3048a7efdff9034991b26f0`；`changes` `902a4c35…9c96d71`、`buildinfo` `5d332415…1be57b`；Version/Architecture/6 软链/4 QM/3 二进制/Depends 无 UOS-only 依赖泄漏全通过；`verify-deepin.sh` 返回 0（14 断言全过），详见 `.tmp/fcitx4-fix/deepin/report.md`。
  - **UOS 20 原机（Qt5/DTK5，fcitx4-only，172.16.83.128，t3）**：`.tmp/fcitx4-fix/uos/pkg/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb`，**12,100,532 字节**，SHA-256 `f6e0c20674ae4e4c9378ce616642abd7972f6f0ce70657c2c82dfa89bc7f0daf`；原机构建、6 条 `/usr/share` 软链与真实 fcitx4 运行状态/重载复核（status0 夹具精确复现工单）通过，`verify-uos.sh` 6/6；详见 `.tmp/fcitx4-fix/uos/report.md`。
  - **限制**：两包均只做解包校验、元数据核验与隔离运行时探针，未在真实系统安装/卸载、未做 GUI 人工验收；本机无 `lintian`；UOS 20 仅按 fcitx4 栈验收；已知问题 F1 保留（见 `docs/verification.md` §13.3、§16），**人工验收时确认接受或后续修复**。
- **历史 alpha1-2 打包与验收（2026-12-25，t1/t3/t4/t9/t11/t12；已被 alpha1-3 取代）**：两树 `debian/changelog` 顶层新增 `0.1.0.0~alpha1-2` 条目（T0 Rime `schema_list` 修复 + UOS/Deepin 方案包映射，注明 t17 已含于 alpha1-1；两树 changelog 哈希一致 `77b58244…`），`tst_package_layout.cpp:358` 包版本断言 alpha1-1→alpha1-2、`:356` 运行时断言保持 alpha1，`version.h` 未动（两树 sha256 `e517e2af…`）；`debian/rules`（sha256 `e3199935…c94661`）与 `debian/links`（sha256 `b9142b1c…4046`）两树均未改。alpha1-2 双树 CTest **28/28**：主树 Deepin 25 7028 checks（C++ 6764 + wrapper 264，`.tmp/t0-uos-rime/deepin/build`）、UOS 20 真机 7189 checks（C++ 6925 + wrapper 264，`~/t9-uos/t0-uos-rime/final-build-on`）。
  - **Deepin 25（Qt6/DTK6，chroot，t4）**：`.tmp/t0-uos-rime/artifacts/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-2_amd64.deb`，**12,161,568 字节**，SHA-256 `f04aa556724923b8b1543f95e68f7d4ee834b357554db09b19f75e469a9b5e4d`；`Installed-Size: 39604`；74 个常规文件 + 7 条软链与 alpha1-1 基线一致；`Depends` 无 UOS-only 依赖泄漏（boost/glog/yaml-cpp/opencc2 零命中）；`rules`/`links` 哈希未变；解包与元数据核验通过。
  - **UOS 20（Qt5/DTK5，fcitx4-only；真机构建，t3）**：`.tmp/t0-uos-rime/artifacts/uos/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-2_amd64.deb`，**12,100,996 字节**，SHA-256 `53200a12456d19441506b08c69f9c28401e56786334f59a60ae8813d76b41b97`（远端构建 + 本地副本复核一致）；121 条目、6 条 `/usr/share` 软链；`Depends` 仅 Qt5/DTK5 栈、无 fcitx5；`Recommends` 含 `fcitx5-rime | fcitx-rime` 双栈备选（打包惯例）；`--version` 输出 `0.1.0.0~alpha1`（预期元数据差异）；真机安装事务全链路验证见 `docs/verification.md` §15。
  - **限制**：两包均只做解包校验、元数据核验与隔离运行时探针，未在真实系统安装/卸载、未做 GUI 人工验收；本机无 `lintian`；UOS 20 仅按 fcitx4 栈验收；已知问题 F1 保留（见 `docs/verification.md` §13.3、§15），**人工验收时确认接受或后续修复**。
- **历史 alpha1-1 打包与验收（2026-12-24，t1/t2/t3/t6/t7/t8/t12；已被 alpha1-2 取代）**：两树版本、测试断言与文档统一为
  `0.1.0.0~alpha1-1`（保留 `debian/links` 6 条软链与 t17 双标题栏、t11 R8 修复）；T1 双树 CTest
  **28/28**（主树 6885 checks、UOS 7056 checks），T6 `verify_final` **289 PASS / 0 FAIL**，t12
  第四轮独立复审 verdict=pass（R8 已关闭）；`debian/rules` 最终新增
  `override_dh_shlibdeps: dh_shlibdeps -Xlib/t9linux/rime-lua` 与
  `override_dh_strip: dh_strip --no-automatic-dbgsym -Xlib/t9linux/rime-lua`
  （sha256 `e3199935241187430712df95ed159061b7a8d0103da2dac197791f4d12c94661`）。
  - **历史 Deepin 25（Qt6/DTK6，chroot，t2）**：`.tmp/package-alpha1/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-1_amd64.deb`，
    **12,151,244 字节**，SHA-256 `bfb238baab3f45d5326ebf02eba3744aa36d6a22d19b90eadde6531178b2e657`；
    `Installed-Size: 39514`，`Depends: libc6 (>= 2.34), libdtk6core (>= 6.7.52), libdtk6widget (>= 6.7.52), libgcc-s1 (>= 3.0), libqt6core6 (>= 6.8.0), libqt6dbus6 (>= 6.8.0), libqt6gui6 (>= 6.2.0), libqt6widgets6 (>= 6.1.2), libstdc++6 (>= 5)`；
    包内 74 个常规文件、7 条软链（6 条 `/usr/share` 入口/图标 + `librime.so.1` 内部软链）、
    `md5sums` 74/74 通过；`verify.sh` **11 组检查全部 PASS**（`ALL CHECKS PASSED (11 check groups)`）；
    6 份 `.desktop` 经 `desktop-file-validate` 退出 0（`Settings;Utility;` 多主分类 hint 保留）；
    隔离运行时 `--version` 输出 `t9-installer 0.1.0.0~alpha1（Qt 6 / DTK 6 (6.7.52)）`、
    `t9-settings 0.1.0.0~alpha1`；随包 `rime-lua` 3 文件大小/哈希与 manifest 一致（framework=fcitx4）。
    构建环境：Deepin 25 chroot，dpkg 1.22.6deepin10、debhelper 13.24.2、cmake 3.31.4、
    qt6-base-dev 6.8.0+dfsg-0deepin42、libdtk6core/libdtk6widget 6.7.52、gcc 12.3.0-17deepin19、
    desktop-file-validate 0.28。详细记录 `.tmp/package-alpha1/deepin/report.md`（历史 attempt2
    失败归档 `logs/attempt2-*` 保留）。
  - **历史 UOS 20（Qt5/DTK5，fcitx4-only；在 UOS 主机打包，t8）**：`.tmp/package-alpha1/uos/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-1_amd64.deb`，
    **12,086,728 字节**，SHA-256 `4bec3dc6b8f3e83756b7cedffd953b4449379b6a39f50b58ccc730eead932375`；
    `Installed-Size: 39292`，`Depends` 仅 Qt5/DTK5 栈（`libc6 (>= 2.14), libdtkcore5 (>= 5.6), libdtkgui5 (>= 5.6), libdtkwidget5 (>= 5.6), libgcc1 (>= 1:3.0), libqt5core5a (>= 5.11.0~rc1), libqt5dbus5 (>= 5.0.2), libqt5gui5 (>= 5.11.0~rc1), libqt5network5 (>= 5.0.2), libqt5printsupport5 (>= 5.0.2), libqt5widgets5 (>= 5.2.0~alpha1), libqt5xml5 (>= 5.0.2), libstdc++6 (>= 5)`），
    历史 t3 旧规则包混入的 `libboost*1.67`/`libgoogle-glog`/`gflags`/`leveldb`/`marisa`/`opencc2`/`yaml-cpp`
    等 UOS-only 库名已消除；包内 74 个常规文件、7 条软链（6 条 `/usr/share` + `librime.so.1`）、
    `md5sums` 74/74；本地 `verify.sh` **255 PASS / 0 FAIL**、远端 `remote-verify.log`
    **98 PASS / 0 FAIL**；`desktop-file-validate` 6/6 退出 0（UOS 真实工具）；`--version` 输出
    `t9-installer 0.1.0.0~alpha1（Qt 5 / DTK 5 (5.6.16)）`、`t9-settings 0.1.0.0~alpha1`；
    `MANIFEST_VERIFY=PASS version=1.4.0+dfsg1-2+lua5.3.6 framework=fcitx4`。构建环境：UOS 20
    主机，qtbase5-dev 5.11.3.84-1+dde、qttools5 5.11.3.3-1+dde+sign、DTK 5.6.16/5.6.20。
    历史 t3 旧规则包 12,086,816 字节（SHA-256 `eecb59e775724af7ce15ae70092d1cf05b6eaa5147e9fc41abf96e6a766baa93`）
    已归档于 `t3-old-rules/`（仅历史）；详细记录 `.tmp/package-alpha1/uos/report.md`
    （首次远端正则误报归档 `remote-verify-first-run-failed.log`）。
  - **6 条 `/usr/share` 软链实测**：两包内均为 3 个 `.desktop` → `/usr/share/applications/`、3 个 SVG → `/usr/share/icons/hicolor/scalable/apps/`，均指向 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/entries/` 对应文件（另 1 条包内 `librime.so.1` 相对软链）；两包 `verify.sh` 均核对通过。
  - **限制**：本机与 UOS 主机均无 `lintian`（未运行）；两包均只做解包校验与隔离运行时探针，
    未在真实系统安装/卸载、未做 GUI 人工验收；UOS 20 仅按 fcitx4 栈验收，未安装/测试/提示
    fcitx5；已知问题 F1 保留（见 `docs/verification.md` §13.3、§14），**人工验收时确认接受或后续修复**。历史中间 alpha2 包
    （UOS t11 12,068,040 字节 `4728eeb1…4264e`、主树 t18 11,155,128 字节）与 UOS t3 旧规则
    alpha1 包不再作为当前交付。
