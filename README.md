# 小白 T9 输入法（Linux）

小白 T9 九宫格输入法在 Linux 上的方案负载、部署安装器、控制中心与配套脚本。支持 Deepin 25、OpenKylin 2.0 SP2、KylinOS V10 SP1、Kylin OS V11 与 UOS 20（Qt 5 / DTK 5 + fcitx4 与 Qt 6 / DTK 6 + fcitx5 双工具链）。

## 组成

| 路径 | 内容 |
| --- | --- |
| `scheme/` | Rime 方案负载：`xiaobai_simp` 方案、主词典、导入词典（含用户可编辑快捷短语词库）、Lua 脚本与默认配置模板 |
| `linux/installer/` | 一键部署安装器 `t9-installer`：环境检查、安装/升级、卸载回滚、诊断日志 |
| `linux/settings/` | 控制中心 `t9-settings`：状态概览、T9 设置、快捷短语、皮肤、诊断与修复（标题栏菜单提供 DTK 标准“关于”对话框），内置 SNI/DBusMenu 托盘 |
| `linux/src/`、`linux/include/` | 公共核心库 `libt9linux`：XDG 路径、环境探测、Rime/ fcitx 控制、事务文件、Onboard 适配等 |
| `linux/resources/` | Onboard T9 布局、PNG/SVG 应用图标与 `.desktop` 入口 |
| `linux/scripts/t9-onboard` | 软键盘启动包装器：部署用户布局、绘制用户背景、在 fcitx4 下部署随包 Rime Lua 运行库 |
| `linux/vendor/rime-lua/` | 面向 fcitx4 / librime 1.4.0 的 Rime Lua 运行库构建脚本与源码补丁（二进制按需生成到 `.tmp/rime-lua`） |
| `debian/` | Debian/`/opt/apps` 打包文件 |
| `docs/` | 使用、构建与打包文档 |

## 设计边界

- 只写当前用户的 XDG 目录；不修改 `/usr/share/rime-data`、`/usr/share/onboard` 等系统文件。
- 直接使用系统已有的 Rime 引擎、`rime_deployer`、`fcitx5-rime`/`fcitx-rime` 与 `onboard`，不替换引擎。
- 不拦截、监听、重写或合成系统键盘事件；键盘映射通过 Rime custom patch 与 Onboard 用户布局声明完成。
- 安装事务、写入、部署/重载失败均如实报告，不静默成功。

## 构建

依赖：CMake ≥ 3.16、C++17 编译器、Qt 6（Core/DBus/Gui/Widgets）与 DTK 6（Core/Widget），或 Qt 5.11+ 与 DTK 5；构建翻译需要 `lrelease`。

可选：生成面向 UOS 20 / fcitx4 的 Rime Lua 运行库到 `.tmp/rime-lua`（未生成时安装树不包含该运行库）：

```bash
bash linux/vendor/rime-lua/build-rime-lua.sh
```

```bash
# 自动检测工具链并执行 配置 → 构建 → 测试
linux/scripts/build.sh --build-dir .tmp/build

# Deepin 25：显式 Qt6/DTK6
cmake -S linux -B .tmp/build-deepin -G Ninja \
  -DT9_QT_MAJOR=6 -DT9_DTK_MAJOR=6 \
  -DT9_BUILD_SETTINGS=ON -DT9_BUILD_INSTALLER=ON -DT9_BUILD_TESTS=ON -DT9_BUILD_TRANSLATIONS=ON
cmake --build .tmp/build-deepin -j4

# UOS 20：显式 Qt5/DTK5（Qt 与 DTK 主版本必须一致）
cmake -S linux -B .tmp/build-uos -G Ninja \
  -DT9_QT_MAJOR=5 -DT9_DTK_MAJOR=5 \
  -DT9_LRELEASE_EXECUTABLE=/usr/lib/qt5/bin/lrelease \
  -DT9_LUPDATE_EXECUTABLE=/usr/lib/qt5/bin/lupdate
cmake --build .tmp/build-uos -j4
```

安装到指定前缀：

```bash
cmake --install .tmp/build-deepin --prefix "$PWD/.tmp/install"
```

## 测试

```bash
ctest --test-dir .tmp/build-deepin --output-on-failure
```

共 30 项 CTest：核心库、安装服务、Rime 部署/补丁、Onboard 布局与包装器、控制中心与服务、安装器离屏/安装树、国际化、打包布局与端到端 CLI 契约。测试只写入 `T9_TEST_TMP`，系统路径通过 `T9_SYSROOT` 映射到夹具。

## 运行

```bash
# 控制中心（默认状态页；支持 status/t9/skin/diagnose）
t9-settings
t9-settings --page t9

# 离线只读 / 离屏截图
t9-settings --offline
t9-settings --page status --screenshot status.png

# 安装器 GUI / 命令行检查
t9-installer
t9-installer --check
```

构建 deb 安装包（支持打包/不打包依赖库）：

```bash
# 默认不打包依赖库
linux/scripts/build-deb.sh --no-bundle-deps

# KylinOS V10 SP1 等依赖不完整环境：打包 Qt/DTK 等依赖库与 DTK 样式插件（libchameleon.so）到 /opt/apps/<appid>/files
linux/scripts/build-deb.sh --bundle-deps --qt 5 --dtk 5

# Deepin 25 / Kylin OS V11 / OpenKylin 2.0 SP2
linux/scripts/build-deb.sh --bundle-deps --qt 6 --dtk 6
```

## 文档

- [控制中心](docs/control-center.md)
- [安装器](docs/installer.md)
- [公共核心库](docs/core-library.md)
- [构建、安装与打包](docs/packaging.md)
- [许可证与第三方组件](docs/licensing.md)

## 许可证

GPL-3.0-or-later。方案负载与第三方组件的许可说明见 [docs/licensing.md](docs/licensing.md)。
