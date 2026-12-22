# 公共核心库（libt9linux）与构建说明

本文说明 `linux/` 下公共核心库 `libt9linux` 的职责边界、模块接口、构建与测试方式、兼容性与安全约束。所有结论以当前 Deepin 25（Qt6/DTK6、fcitx5）环境的实际构建与测试为准；Qt5/DTK5 与 fcitx4 只保留代码级兼容设计，**未在旧工具链/旧输入法框架上验证**。

## 1. 定位与边界

- **只做“公共能力”，不做界面**：`libt9linux` 是静态库，为安装工具、控制中心等 GUI 前端提供路径解析、环境探测、方案安装/回滚、Rime 部署、fcitx 重载与 onboard 适配等可测试能力；GUI 前端位于 `linux/installer/`（见 `docs/installer.md`）与 `linux/settings/`（见 `docs/control-center.md`），建立在本库之上并各自独立构建。
- **不修改系统目录**：所有写操作只面向当前用户的 XDG 目录（`$XDG_CONFIG_HOME`、`$XDG_DATA_HOME`、`$XDG_STATE_HOME`）；禁止写入 `/usr/share/rime-data` 及其 sysroot 映射（`FileTransaction::isProtectedPath` 显式拦截）。Rime 方案启用、按键映射等一律通过用户目录 `default.custom.yaml` / `*.custom.yaml` 的 custom patch 声明，**不修改 `/usr/share/rime-data/default.yaml`**。
- **不硬编码 fcitx5**：fcitx 框架抽象为 `FcitxFramework {Fcitx5, Fcitx4}`，用户目录、profile、可执行文件与重载命令均由 `FcitxController` / `XdgPaths` 按框架计算；框架选择可自动探测或由请求指定。
- **不内置、不打包 Rime 引擎**：调用宿主已有的 `rime_deployer --build` 与 fcitx 自身的重载/激活命令；未找到时给出明确的中文提示。
- **安全合规（用户确认的硬约束）**：代码不拦截/监听/重写/合成系统键盘事件，不使用全局键盘钩子、evdev/uinput、XRecord/XGrabKey、XTest、xdotool/ydotool/wtype、keyd/kanata/interception、udev hwdb、setxkbmap/xmodmap，不读取 `/dev/input`，不自动切换 NumLock/CapsLock，不以 root/pkexec 执行按键映射。`OnboardAdapter` 只做布局发现、启动/显示/隐藏与用户级 `gsettings` 配置；`DependencyInstaller` 只构造 `pkexec + 包管理器` 命令，不自动执行。

## 2. 目录结构

```
linux/
├── CMakeLists.txt              # 双工具链构建、安装与测试定义
├── cmake/t9linuxConfig.cmake.in
├── include/t9linux/            # 公共头文件（对外唯一入口 t9linux/t9linux.h）
├── src/                        # 实现
├── translations/               # Qt 翻译源（t9-installer、t9-settings × zh_CN、en_US）
├── resources/                  # Onboard 布局、应用 SVG 图标与桌面入口
├── tests/                      # 基于 QProcess 隔离的单元/服务级测试（13 个可执行）
├── scripts/build.sh            # 配置 → 构建 → 测试 → 可选安装
└── build*/                     # 构建产物（被 .gitignore 忽略）
```

## 3. 模块与公共接口

| 模块 | 头文件 | 职责 |
| --- | --- | --- |
| 总入口 | `t9linux/t9linux.h` | 包含全部公共头文件 |
| 版本 | `t9linux/version.h` | `T9_LINUX_VERSION`、编译期 `T9_QT_MAJOR` / `T9_DTK_MAJOR` |
| 应用身份 | `t9linux/app_identity.h` | 应用 AppID（`cn.org.huansoft.xiaobai-t9-ime`，与 Debian 包名及 `/opt/apps` 布局对齐）、安装器/控制中心桌面入口与图标名（`<appid>.installer`、`<appid>.settings`）、可执行文件名，以及随已安装翻译切换的界面显示名 |
| 国际化 | `t9linux/i18n.h` | 语言标签规范化与选择（`--lang` 显式值 > `T9_LANG` > `LC_ALL`/`LC_MESSAGES`/`LANG` > `zh_CN`）；翻译目录解析（`T9_I18N_DIR` 仅接受绝对路径，或 `<appDir>/../share/t9linux/i18n`，经 `XdgPaths::resolveSystemPath` 映射，不搜索 cwd/源码树）；`installTranslator` 替换加载 `<catalog>_<tag>.qm`；`runtimeApplicationDirectory()` 兼容 ELF 加载器启动场景 |
| 路径 | `t9linux/xdg_paths.h` | 解析 `HOME`、XDG 目录（支持 `T9_SYSROOT` 将系统路径映射到 sysroot 供测试）；`rimeUserDir(framework)`（fcitx5=`$XDG_DATA_HOME/fcitx5/rime`，fcitx4=`$XDG_CONFIG_HOME/fcitx/rime`）、`fcitxProfilePath(framework)`、`onboardConfigDir()`、`transactionsDir()`、`rimeSharedDataDirs()`、`onboardLayoutDirs()` |
| 框架 | `t9linux/framework.h` | `FcitxFramework` 枚举、ID 与显示名（“Fcitx 5”/“Fcitx 4”） |
| 环境探测 | `t9linux/environment.h` | `EnvironmentProbe::detect` 探测 OS/架构/glibc、Qt/DTK、librime 及插件（lua、octagram）、`rime_deployer`、fcitx4/fcitx5 安装与运行状态、Rime 插件可用性、onboard、pkexec 与包管理器；`Environment::issues()` 输出中文缺失提示 |
| 进程封装 | `t9linux/process.h` | `Command`、`ProcessResult`、`Process::run`（带超时、标准输出/错误分离）、`Executables::find`（按 PATH 与 sysroot 查找可执行文件） |
| Rime custom patch | `t9linux/rime_patch.h` | 解析/合并 `default.custom.yaml` 的 `patch:` 块：启用方案（`schema_list` 追加且去重）、写入任意 key 的 YAML 值、保留用户已有配置与注释；生成 `*.custom.yaml` 合并 |
| fcitx profile | `t9linux/profile_merge.h` | 解析 `[Profile]`/`[Groups/0]` 节，启用 `rime` 输入法并设为默认；保留用户组与其他输入法；fcitx5 写 `fcitx5/profile`，fcitx4 写 `fcitx/profile` |
| 事务文件 | `t9linux/transaction.h` | `FileTransaction`：`begin`→`writeFile`/`copyFile`/`removeFile`→`commit`/`rollback`；首次触碰路径先备份；同目录临时文件 + fsync + rename 原子替换；保留原权限；清单 `manifest.json` 位于 `$XDG_STATE_HOME/t9linux/transactions/<id>/`；支持 `list`、`restore`、`restoreLatest`、`restoreAll`（卸载恢复） |
| Rime 部署 | `t9linux/rime_deployer.h` | 解析 `rime_deployer`、选择共享数据目录、构造并执行 `rime_deployer --build <userDir> <sharedDir> [staging]`、可注入执行器（测试用） |
| Rime 部署适配 | `t9linux/fcitx_controller.h` | 重载 fcitx（`fcitx5-remote -r` / `fcitx-remote -r`）、启动、激活输入法（`fcitx5-remote -s <im>`）、检查运行状态与 Rime 插件可用性 |
| 安装服务 | `t9linux/install_service.h` | `InstallService`：`preflight` 只校验并生成计划；`install` 在一个事务中复制方案文件、合并 `default.custom.yaml`、更新 fcitx profile，提交后执行 Rime 部署与可选重载，任一步失败自动回滚；`uninstall` 恢复安装事务并按需重载/重新部署。已存在的方案文件需 `force=true` 才覆盖；`default.custom.yaml` 与 profile 始终合并保留用户内容 |
| onboard 适配 | `t9linux/onboard_adapter.h` | 发现用户布局（`$XDG_DATA_HOME/onboard/layouts`，优先）与系统布局（`/usr/share/onboard/layouts` 经 sysroot 映射）；默认布局按 `xiaobai-t9` → `Phone` → `Compact` → 首个可用布局的优先级选择（无可用布局返回空）；构造 `onboard` 启动命令与 `gsettings set org.onboard layout <布局>` 用户级配置命令；通过会话 D-Bus `org.onboard.Onboard` 调用 `Show`/`Hide`/`ToggleVisible`（控制中心首版仅启动 onboard，未接入显隐切换）；不合成按键 |
| 依赖安装入口 | `t9linux/dependency_installer.h` | `missingPackageSuggestions` 根据环境生成建议包名；`isValidPackageName` 严格校验（`\A[a-z0-9][a-z0-9+.-]*\z`）；`buildInstallCommand` 只构造 `pkexec <包管理器> install -y ...` 命令，供 GUI 在用户确认后执行 |

## 4. 构建与测试

前置（当前已验证环境）：CMake ≥ 3.16、C++17 编译器、Qt6 Core/DBus、DTK6 Core（`dtk6core`），以及用于编译翻译的 `lrelease`（Qt 工具包或 `-DT9_LRELEASE_EXECUTABLE=<路径>`；沙箱可用 `.tmp/toolchain/bin/t9-lrelease`）。`lupdate` 仅在显式执行 `t9-update-translations` 目标时使用（`-DT9_LUPDATE_EXECUTABLE=<路径>` 可覆盖），不参与默认构建。Qt5/DTK5 对应包未安装、未验证。

```bash
# 默认：自动检测 Qtv（优先 Qt6/DTK6）→ 构建 → 运行全部测试
linux/scripts/build.sh

# 显式指定工具链与构建目录（Qt 与 DTK 主版本必须一致，禁止混用）
linux/scripts/build.sh --qt 6 --dtk 6 --build-dir linux/build-qt6

# 只构建不测试 / 只配置 / 测试通过后安装到指定前缀
linux/scripts/build.sh --no-tests
linux/scripts/build.sh --configure-only
linux/scripts/build.sh --install "$HOME/.local"
```

- 构建目录只允许位于 `linux/build*` 或项目根 `.tmp/` 下（脚本内置安全校验）。
- 在受限沙箱中调用宿主 rootfs 工具链时，可通过环境变量指定包装器：`T9_CMAKE`（cmake）、`T9_CTEST`（ctest）、`T9_CMAKE_ARGS_FILE`（逐行 CMake 参数文件，含编译器与 `T9_TEST_RUNNER` 运行前缀）。
- 测试只写入构建目录下的 `test-tmp/`（`T9_TEST_TMP`），每个测试用独立子目录并自行清理；系统路径一律通过 `T9_SYSROOT` 映射到测试夹具，不触碰宿主 `/usr/share` 与真实用户配置。
- 安装规则安装静态库 `libt9linux.a`、公共头文件 `t9linux/*.h` 与 CMake 包配置（`t9linuxConfig.cmake`、`t9linuxTargets.cmake`，导出目标 `t9linux::t9linux`）；顶层工程同时安装 `t9-installer`、`t9-settings` 到 `<prefix>/bin`，方案/Onboard 资源到 `${CMAKE_INSTALL_DATADIR}/t9linux/{scheme,onboard}`，编译后的 4 个翻译文件到 `${CMAKE_INSTALL_DATADIR}/t9linux/i18n/`（`T9_BUILD_TRANSLATIONS=ON` 时），以及两套应用图标 `${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps/<appid>.{installer,settings}.svg` 与桌面入口 `${CMAKE_INSTALL_DATADIR}/applications/<appid>.{installer,settings}.desktop`（以 `share/` 为前缀示例；`/opt/apps` 打包布局由集成任务落地）。
- 翻译构建：`T9_BUILD_TRANSLATIONS` 默认 ON，要求可用的 `lrelease`（缺失时配置报错并给出安装/覆盖提示；置 OFF 时跳过 `.qm` 生成与安装并给出警告）。`lrelease -silent <ts> -qm <qm>` 将 `translations/<catalog>_{zh_CN,en_US}.ts` 编译到 `<build>/translations/`；`t9-update-translations` 仅显式调用 `lupdate -no-obsolete -locations none` 从 CMake 固定的源码列表提取，不自动改写 `.ts`。

### 4.1 测试清单（当前环境：13/13 通过）

| 测试 | 覆盖内容 |
| --- | --- |
| `tst_xdg_paths` | HOME/XDG 解析、`T9_SYSROOT` 映射、fcitx5/fcitx4 用户目录与 profile、onboard 布局目录、XDG 相对项过滤 |
| `tst_executables_process` | PATH 查找、sysroot 查找、命令展示与引号、进程超时/退出码/输出捕获 |
| `tst_fcitx_profile` | fcitx5/fcitx4 profile 启用 `rime`、设默认、保留已有组与输入法、幂等合并 |
| `tst_rime_patch` | `default.custom.yaml` patch 合并/启用方案/去重/写 key、保留注释、缩进错误诊断、`*.custom.yaml` 合并 |
| `tst_transaction` | 备份/原子写/权限保持、提交与回滚、失败恢复、新建目录清理、`restoreLatest`/`restoreAll`、无 HOME 处理、符号链接/受保护路径拒绝 |
| `tst_environment` | 探测夹具下的 fcitx5/fcitx4、librime 插件、`rime_deployer`、onboard、pkexec、问题提示与摘要、`detectRunning` 开关 |
| `tst_fcitx_controller` | fcitx5/fcitx4 路径与可执行文件、运行检查、重载/启动/激活命令、Rime 插件可用性 |
| `tst_onboard_adapter` | 用户/系统布局优先级、布局可用性、启动与 `gsettings` 命令构造、D-Bus 不可用降级（测试进程显式指向不存在的会话总线，避免触碰宿主会话） |
| `tst_rime_deployer` | `rime_deployer` 解析与共享目录探测、`--build` 命令构造与参数校验、受保护路径拒绝、注入执行器成功/失败/超时/告警 |
| `tst_dependency_installer` | 包名校验（含换行注入拒绝）、缺失包建议、`pkexec`+`apt-get`/`dnf`/`yum` 命令构造与回退 |
| `tst_install_service` | 隔离 XDG 下的 preflight 计划、首次安装（复制方案/合并 custom patch/profile/部署/重载）、无 force 拒绝、force 更新、卸载恢复与重新部署、fcitx4 路径、失败自动回滚、系统 `default.yaml` 未被改动 |
| `tst_i18n` | 语言标签规范化/选择优先级（`--lang`、`T9_LANG`、`LC_*`/`LANG`）、翻译目录候选与 `T9_SYSROOT` 映射、拒绝 cwd/源码树/相对路径、Qt 加载器启动下的 `runtimeApplicationDirectory()`、`installTranslator` 实际加载 zh_CN/en_US `.qm` 并验证翻译文本与替换/失败语义、`t9::app_identity` 名称与显示名 |

## 5. 兼容性与约束

- **C++17、CMake ≥ 3.16**；不混用 Qt5/Qt6 或 DTK5/DTK6。
- **双工具链**：CMake 按 DTK 官方兼容模板实现：Qt6 用 `Qt6::Core`/`Qt6::DBus` + `Dtk6::Core`（`Dtk6::Core` 优先，回退 `Dtk::Core`）；Qt5 用 `Qt5::Core`/`Qt5::DBus` + `Dtk::Core`。自动检测优先 Qt6/DTK6，可用 `-DT9_QT_MAJOR=5 -DT9_DTK_MAJOR=5` 显式切换；两者主版本不一致时配置直接报错。当前仅 Qt6/DTK6 实际构建验证，**Qt5/DTK5 未验证**。
- **避免 glibc > 2.28 API**：源码未使用 `std::filesystem`、`statx`、`copy_file_range` 等新接口；glibc 版本仅通过 `gnu_get_libc_version()` 只读探测。旧 glibc 构建仍待用户提供调试机验证。
- **fcitx4 未验证**：`FcitxFramework::Fcitx4` 的路径、可执行文件与 profile 适配均有实现并在单元测试中构造命令验证，但宿主无 fcitx4 运行时，未做真实重载/部署验证；`dependency_installer` 对 fcitx4 的建议包名（`fcitx-rime`）仅为 Debian 系设计建议。
- **不自动执行提权操作**：`DependencyInstaller` 只返回命令（`pkexec` 是否存在由环境探测确认），执行与确认由 GUI 前端负责。

## 6. 已验证与未验证清单

已验证（Deepin 25 沙箱 + 宿主 rootfs 工具链）：

- 统一构建（`.tmp/t2-build`，2026-12-22）配置、编译与全部 18 项 CTest 通过（`libt9linux` 13 项 + 控制中心 2 项 + 安装器 3 项，`100% tests passed, 0 tests failed out of 18`，共 2804 checks；其中 `tst_i18n` 103 checks、`tst_installer_core` 302 checks、`tst_install_tree` 110 checks）；全量历史回归与隔离端到端验证见 `docs/verification.md`。
- `cmake --install <build> --prefix <临时前缀>` 安装树验证（`tst_install_tree` 与 t2 手工前缀检查）：`bin/t9-installer`、`bin/t9-settings`、`share/t9linux/scheme/`（完整复制 `scheme/` 22 个文件：`manifest.json`、`README.md`、`default.custom.yaml` 模板与 19 个方案负载；清单 20 项跳过模板后逐项校验 19 个普通文件）、`share/t9linux/onboard/{xiaobai-t9.onboard,xiaobai-t9.svg}`、`share/t9linux/i18n/` 4 个 `.qm`（9214/6609/2837/2034 字节）、`share/icons/hicolor/scalable/apps/` 2 个应用图标 SVG 与 `share/applications/` 2 个桌面入口完整落盘；安装后的 `t9-installer --check --json` 自动定位前缀内 `share/t9linux/{scheme,onboard}`（`ready=true`、`scheme.fileCount=19`、`framework.selected=fcitx5`），安装后的 `t9-settings --screenshot` 生成 PNG。所有写入位于 `T9_TEST_TMP` 或临时前缀。
- 安装器/控制中心不再从 cwd 或源码树自动搜索资源：仅接受 `--scheme-dir`/`--resources-dir`、`T9_INSTALLER_{SCHEME,RESOURCES}_DIR` 与安装后应用相对路径 `<appDir>/../share/t9linux/{scheme,onboard}`；`<appDir>` 经 `t9::i18n::runtimeApplicationDirectory()` 解析并在 ELF 加载器启动时回退到 `argv[0]`。翻译目录同理仅 `T9_I18N_DIR` 或 `<appDir>/../share/t9linux/i18n`。
- 静态库安装到临时前缀（`.tmp/` 下）：头文件、`libt9linux.a`、CMake 包配置完整，验证后已清理。
- 安全扫描：`include/`、`src/`、`scripts/`、`tests/`、`CMakeLists.txt` 中未出现 evdev/uinput/XRecord/XGrabKey/XTest/xdotool/ydotool/wtype/keyd/kanata/interception/xkbmap/xmodmap/`/dev/input`/hwdb 等调用或路径。
- 隔离 XDG 下的真实 `rime_deployer --build` 部署与探针验证（`KP_6`、`KP_4` keysym 输入得到 `64` 候选）、安装/卸载恢复与失败回滚，见 `docs/verification.md`。

未验证（待用户提供环境）：

- fcitx5 守护进程运行中的 `fcitx5-remote -r` 重载及真实桌面交互选词/切换输入法（集成验证时 fcitx5 未运行，重载按设计跳过：`reloaded=false`）。
- onboard 真实桌面弹窗、布局渲染与 `gsettings` 默认布局持久化（隔离 XDG 下仅验证布局安装/移除、发现与卸载恢复）。
- Qt5/DTK5 构建、fcitx4 运行时、glibc 2.28 构建。
