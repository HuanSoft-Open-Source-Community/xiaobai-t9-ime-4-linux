# 公共核心库（libt9linux）与构建说明

本文说明 `linux/` 下公共核心库 `libt9linux` 的职责边界、模块接口、构建与测试方式、兼容性与安全约束。本轮审计修复（F-C01..F-C15 / F-01..F-07）后，主树在 Deepin 25（Qt6/DTK6/fcitx5）最终字节构建通过 CTest 28/28（7220 checks），UOS 20 工作树（`master-uos-v20`，`.tmp/uos-v20`；Qt 5.11.3、DTK 5.6.x、fcitx 4.2.9、glibc 2.28）在原机 172.16.83.128 完成 Ninja 全量构建（127/127 目标）与 CTest 28/28（7329 checks）。当前记录见 `docs/verification.md` §17；历史 t17 收尾（6885 / 7056 checks，§13）、alpha1-3（7054 / 7215 checks，§16）、alpha1-2（7028 / 7189 checks，§15）与更早 t5/t6（§7、§12）保留为历史。主树自身仍没有 Qt5/DTK5 与 fcitx4 运行环境。

## 1. 定位与边界

- **只做“公共能力”，不做界面**：`libt9linux` 是静态库，为安装工具、控制中心等 GUI 前端提供路径解析、环境探测、方案安装/回滚、Rime 部署、fcitx 重载与 onboard 适配等可测试能力；GUI 前端位于 `linux/installer/`（见 `docs/installer.md`）与 `linux/settings/`（见 `docs/control-center.md`），建立在本库之上并各自独立构建。
- **不修改系统目录**：所有写操作只面向当前用户的 XDG 目录（`$XDG_CONFIG_HOME`、`$XDG_DATA_HOME`、`$XDG_STATE_HOME`）；禁止写入 `/usr/share/rime-data` 及其 sysroot 映射（`FileTransaction::isProtectedPath` 显式拦截）。Rime 方案启用、按键映射等一律通过用户目录 `default.custom.yaml` / `*.custom.yaml` 的 custom patch 声明，**不修改 `/usr/share/rime-data/default.yaml`**。
- **不硬编码 fcitx5**：fcitx 框架抽象为 `FcitxFramework {Fcitx5, Fcitx4}`，用户目录、profile、可执行文件与重载命令均由 `FcitxController` / `XdgPaths` 按框架计算；框架选择可自动探测或由请求指定。
- **不替换系统 Rime 引擎**：调用宿主已有的 `rime_deployer --build` 与 fcitx 自身的重载/激活命令；未找到时给出明确的中文提示。UOS 20 等 fcitx4 环境的系统 librime 不带 Lua 插件，项目随包提供预构建的 `linux/vendor/rime-lua/`（librime 1.4.0、librime-lua d284336、Lua 5.3.6、fcitx-rime 0.3.2），由 `RimeRuntime` 校验并仅部署到当前用户的 `$XDG_CONFIG_HOME/fcitx/lib` 与 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json`（fcitx5 跳过），不写入系统库目录。
- **安全合规（用户确认的硬约束）**：代码不拦截/监听/重写/合成系统键盘事件，不使用全局键盘钩子、evdev/uinput、XRecord/XGrabKey、XTest、xdotool/ydotool/wtype、keyd/kanata/interception、udev hwdb、setxkbmap/xmodmap，不读取 `/dev/input`，不自动切换 NumLock/CapsLock，不以 root/pkexec 执行按键映射。`OnboardAdapter` 只做布局发现、启动/显示/隐藏与用户级 `gsettings` 配置；`DependencyInstaller` 只构造 `pkexec + 包管理器` 命令，不自动执行。软键盘背景由独立的 `t9-onboard` 包装器按用户配置叠加，不监听也不合成按键；该包装器在启动 Onboard 前把随包 `xiaobai-t9.onboard`/`.svg` 原子部署到 `$XDG_DATA_HOME/onboard/layouts`（拒绝符号链接、资源缺失或失败时告警并回退系统布局，不写 `/usr/share/onboard`）。

## 2. 目录结构

```
linux/
├── CMakeLists.txt              # 双工具链构建、安装与测试定义
├── cmake/t9linuxConfig.cmake.in
├── include/t9linux/            # 公共头文件（对外唯一入口 t9linux/t9linux.h）
├── src/                        # 实现
├── translations/               # Qt 翻译源（t9-installer、t9-settings × zh_CN、en_US）
├── resources/                  # Onboard 布局、应用 SVG 图标与桌面入口
├── vendor/rime-lua/            # 随包 fcitx4 Rime Lua 运行库（UOS 20 构建，仅部署到用户目录）
├── tests/                      # 基于 QProcess 隔离的单元/服务级测试（16 个测试）
├── settings/                   # 控制中心（5 个页面 + 内置托盘，8 个测试）
├── installer/                  # 安装器（3 个测试，含离屏与安装树）
├── scripts/build.sh            # 配置 → 构建 → 测试 → 可选安装
└── build*/                     # 构建产物（被 .gitignore 忽略）
```

## 3. 模块与公共接口

| 模块 | 头文件 | 职责 |
| --- | --- | --- |
| 总入口 | `t9linux/t9linux.h` | 包含全部公共头文件 |
| 版本 | `t9linux/version.h` | `T9_LINUX_VERSION`、编译期 `T9_QT_MAJOR` / `T9_DTK_MAJOR` |
| 应用身份 | `t9linux/app_identity.h` | 应用 AppID（`cn.org.huansoft.xiaobai-t9-ime`，与 Debian 包名及 `/opt/apps` 布局对齐）、安装器/控制中心/软键盘桌面入口与图标名（`<appid>.installer`、`<appid>.settings`、`<appid>.keyboard`；`keyboard` 为经 `t9-onboard` 包装器启动系统 `onboard` 的第三入口）、可执行文件名（`t9-installer`、`t9-settings`、`t9-onboard`），以及随已安装翻译切换的界面显示名 |
| 国际化 | `t9linux/i18n.h` | 语言标签规范化与选择（`--lang` 显式值 > `T9_LANG` > `LC_ALL`/`LC_MESSAGES`/`LANG` > `zh_CN`）；翻译目录解析（`T9_I18N_DIR` 仅接受绝对路径，或 `<appDir>/../share/t9linux/i18n`，经 `XdgPaths::resolveSystemPath` 映射，不搜索 cwd/源码树）；`installTranslator` 替换加载 `<catalog>_<tag>.qm`；`runtimeApplicationDirectory()` 兼容 ELF 加载器启动场景 |
| 路径 | `t9linux/xdg_paths.h` | 解析 `HOME`、XDG 目录（支持 `T9_SYSROOT` 将系统路径映射到 sysroot 供测试）；`rimeUserDir(framework)`（fcitx5=`$XDG_DATA_HOME/fcitx5/rime`，fcitx4=`$XDG_CONFIG_HOME/fcitx/rime`）、`fcitxProfilePath(framework)`、`onboardConfigDir()`、`transactionsDir()`、`rimeSharedDataDirs()`、`onboardLayoutDirs()` |
| 框架 | `t9linux/framework.h` | `FcitxFramework` 枚举、ID 与显示名（“Fcitx 5”/“Fcitx 4”） |
| 环境探测 | `t9linux/environment.h` | `EnvironmentProbe::detect` 探测 OS/架构/glibc、Qt/DTK、librime 及插件（lua、octagram）、`rime_deployer`、fcitx4/fcitx5 安装与运行状态、Rime 插件可用性、onboard、pkexec 与包管理器；`Environment::issues()` 输出中文缺失提示 |
| 进程封装 | `t9linux/process.h` | `Command`、`ProcessResult`、`Process::run`（带超时、标准输出/错误分离）、`Executables::find`（按 PATH 与 sysroot 查找可执行文件） |
| Rime custom patch | `t9linux/rime_patch.h` | 解析/合并 `default.custom.yaml` 的 `patch:` 块：`analyzeSharedSchemaList(sharedDirs)` 分析共享目录（返回 parsed/listedSchemas/availableSchemas/missingSchemas/error，只列出 `schema_list` 中实际存在 `<id>.schema.yaml` 的项）、`schemaFileExists(dirs,id)`、`listedSchemaIds(content)`（读 `patch.schema_list` 与 `patch.schema_list/+`）、`effectiveSchemaList(sharedAvailable,userSchemaIds,availableDirs,enableSchemaId)`（共享可用保序 + 用户可用保留 + 末尾确保 `enableSchemaId`）、`mergeEffectiveSchemaList(existing,effective,&merged,&changed,&error)`（写显式 `schema_list`、移除 `schema_list/+`、保留其它 patch 键/注释/换行，幂等 `changed=false`）；保留 `enableSchema()` 旧追加语义仅作共享 `default.yaml` 不可解析时的回退；写入任意 key 的 YAML 值、保留用户已有配置与注释；生成 `*.custom.yaml` 合并 |
| fcitx profile | `t9linux/profile_merge.h` | 解析 `[Profile]`/`[Groups/0]` 节，启用 `rime` 输入法并设为默认；保留用户组与其他输入法；fcitx5 写 `fcitx5/profile`，fcitx4 写 `fcitx/profile` |
| 事务文件 | `t9linux/transaction.h` | `FileTransaction`：`begin`→`writeFile`/`copyFile`/`removeFile`→`commit`/`rollback`；首次触碰路径先备份；同目录临时文件 + fsync + rename 原子替换；保留原权限；清单 `manifest.json` 位于 `$XDG_STATE_HOME/t9linux/transactions/<id>/`；支持 `list`、`restore`、`restoreLatest`、`restoreAll`（卸载恢复） |
| Rime 部署 | `t9linux/rime_deployer.h` | 解析 `rime_deployer`、选择共享数据目录、构造并执行 `rime_deployer --build <userDir> <sharedDir> [staging]`、可注入执行器（测试用） |
| Rime 部署适配 | `t9linux/fcitx_controller.h` | 重载 fcitx（`fcitx5-remote -r` / `fcitx-remote -r`）、启动、激活输入法（`fcitx5-remote -s <im>`）、检查运行状态与 Rime 插件可用性 |
| 安装服务 | `t9linux/install_service.h` | `InstallService`：`preflight` 只校验并生成计划；`install` 在提交前用 `FileTransaction` 保证原子性，提交后执行 Rime 部署与可选重载；**提交后任一步失败不再自动回滚**：三个文件保留，返回 `out.ok=false`，文案区分「已保存/未生效」并提示可重试或手动重启 fcitx；`uninstall` 恢复安装事务并按需重载/重新部署。已存在的方案文件需 `force=true` 才覆盖；`default.custom.yaml` 与 profile 始终合并保留用户内容；按共享判据 `rimeSupportsSendSequence` / `adaptSchemaBindingsForLibrime` 在提交前按 librime 版本适配用户目录 `xiaobai_simp.schema.yaml` 的 10 条数字键绑定，并对受管 `xiaobai_simp.custom.yaml` 数字键绑定降级（1.4.0/未知版本 10 条 `{accept: N, send: N, when: always}`，权限按 `::stat().st_mode & 0777` 保留；≥1.5 保持上游 `send_sequence`；1.4.0 不自动附带 Return） |
| onboard 适配 | `t9linux/onboard_adapter.h` | 发现用户布局（`$XDG_DATA_HOME/onboard/layouts`，优先）与系统布局（`/usr/share/onboard/layouts` 经 sysroot 映射）；默认布局按 `xiaobai-t9` → `Phone` → `Compact` → 首个可用布局的优先级选择（无可用布局返回空）；`startCommand()` 优先构造 `t9-onboard --layout <布局> [--size WxH] [--xid] ...`（包装器不存在时回退到系统 `onboard`），`wrapperExecutable()`/`findWrapperExecutable()` 按应用目录及其 `../bin`、`PATH`/`T9_SYSROOT` 查找包装器；构造 `gsettings set org.onboard layout <布局>` 用户级配置命令；通过会话 D-Bus `org.onboard.Onboard` 调用 `Show`/`Hide`/`ToggleVisible`（控制中心托盘使用）；不合成按键。`t9-onboard` 包装器只读用户背景文件 `$XDG_CONFIG_HOME/t9linux/onboard-background.png` 并在 Onboard 窗口内绘制，不改按键行为、不写配置；启动前把随包 `xiaobai-t9.onboard`/`.svg` 原子部署到用户 `$XDG_DATA_HOME/onboard/layouts`（拒绝符号链接、不写系统目录，失败告警并回退系统布局）；在 fcitx4 + fcitx-rime 环境启动前还部署随包 Rime Lua 运行库到 `$XDG_CONFIG_HOME/fcitx/lib`（拒绝覆盖非 T9 部署文件；新部署且 fcitx4 运行中时经 `fcitx-remote -e` 后 `fcitx -d` 重启，失败告警并继续） |
| Rime Lua 运行库 | `t9linux/rime_runtime.h` | `RimeRuntime`：校验随包 `manifest.json` 与文件哈希，解析运行库位置（显式 override > 编译期目录 > 应用相对路径）；仅面向 fcitx4，将 `fcitx-rime.so` 与 `librime.so.1` 部署到用户 `$XDG_CONFIG_HOME/fcitx/lib`（经 `FileTransaction` 原子提交，拒绝符号链接/非普通文件，已是最新不写入），并写入标记 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json`；`ensureInstalled` 在运行期跳过 fcitx5、随包缺失/损坏时告警或返回明确错误 |
| 依赖安装入口 | `t9linux/dependency_installer.h` | `missingPackageSuggestions(environment, missingSchemaIds=QStringList())` 双路径生成建议包名：显式 `missingSchemaIds` 或自动 `analyzeSharedSchemaList(rimeSharedDataDirs)`；按发行版映射（`osPrettyName` 大小写不敏感）：UOS/UnionTech → `librime-data-*`、Deepin → `rime-data-*`，其它/空不映射；映射表 `bopomofo`/`bopomofo_tw` → `bopomofo`、`cangjie5` → `cangjie5`、`terra_pinyin` → `terra-pinyin`、`stroke` → `stroke`、`luna_pinyin`/`luna_pinyin_simp`/`luna_pinyin_fluency`/`luna_pinyin_tw`/`luna_quanpin` → `luna-pinyin`；未知 schema 跳过；`appendUnique` 去重；仅建议不自动安装。UOS 树 `packageForEnvironment()` 另把 `rime-data-*` 转为 `librime-data-*`。`isValidPackageName` 严格校验（`\A[a-z0-9][a-z0-9+.-]*\z`）；`buildInstallCommand` 只构造 `pkexec <包管理器> install -y ...` 命令，供 GUI 在用户确认后执行 |

## 4. 构建与测试

前置（已验证环境）：CMake ≥ 3.16、C++17 编译器、Qt6 Core/DBus、DTK6 Core（`dtk6core`），以及用于编译翻译的 `lrelease`（Qt 工具包或 `-DT9_LRELEASE_EXECUTABLE=<路径>`；沙箱可用 `.tmp/toolchain/bin/t9-lrelease`）。`lupdate` 仅在显式执行 `t9-update-translations` 目标时使用（`-DT9_LUPDATE_EXECUTABLE=<路径>` 可覆盖），不参与默认构建。Qt5/DTK5 工具链已在 UOS 20 工作树用 Qt 5.11.3 / DTK 5.6.16 全量构建验证（见 §5 与 `docs/verification.md` §7、§12）；本机 Deepin 25 仅验证 Qt6/DTK6。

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
- 安装规则安装静态库 `libt9linux.a`、公共头文件 `t9linux/*.h` 与 CMake 包配置（`t9linuxConfig.cmake`、`t9linuxTargets.cmake`，导出目标 `t9linux::t9linux`）；顶层工程同时安装 `t9-installer`、`t9-settings` 与 Python 包装器 `t9-onboard` 到 `<prefix>/bin`，方案（`manifest.json` 22 个条目，跳过 `default.custom.yaml` 模板后 21 个可安装负载）/Onboard 资源到 `${CMAKE_INSTALL_DATADIR}/t9linux/{scheme,onboard}`，编译后的 4 个翻译文件到 `${CMAKE_INSTALL_DATADIR}/t9linux/i18n/`（`T9_BUILD_TRANSLATIONS=ON` 时），以及三套应用图标 `${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps/<appid>.{installer,settings,keyboard}.svg` 与桌面入口 `${CMAKE_INSTALL_DATADIR}/applications/<appid>.{installer,settings,keyboard}.desktop`（以 `share/` 为前缀示例；软键盘入口 `Exec=t9-onboard --layout xiaobai-t9 --size 380x413`；`/opt/apps` 打包布局见 [`docs/packaging.md`](packaging.md)）。`linux/vendor/rime-lua/manifest.json` 存在时，随包 Rime Lua 运行库安装到 `${CMAKE_INSTALL_LIBDIR}/t9linux/rime-lua/`（`fcitx-rime.so`、`librime.so.1` 符号链接与 `librime.so.1.4.0`、`manifest.json`），缺失时配置给出警告。
- 翻译构建：`T9_BUILD_TRANSLATIONS` 默认 ON，要求可用的 `lrelease`（缺失时配置报错并给出安装/覆盖提示；置 OFF 时跳过 `.qm` 生成与安装并给出警告）。`lrelease -silent <ts> -qm <qm>` 将 `translations/<catalog>_{zh_CN,en_US}.ts` 编译到 `<build>/translations/`；`t9-update-translations` 仅显式调用 `lupdate -no-obsolete -locations none` 从 CMake 固定的源码列表提取，不自动改写 `.ts`。

### 4.1 测试清单（`linux/tests` 核心/资源/包装器测试：17/17 通过；全工程 28/28 见 `docs/verification.md` §3.1）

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
| `tst_onboard_layout` | `xiaobai-t9.onboard` 与 SVG 结构一致性：32 键（9 个顶部候选键 + 20 个 T9 输入键 + `settings`/`move`/`hide` 工具栏键，`move` 为 Onboard 原生移动按钮）、键 id/顺序/keysym/标签、候选行位置、九宫格与方向键几何不重叠不越界（1160 checks） |
| `tst_package_layout` | `debian/` 元数据（包名、依赖、安装规则、`debian/links` 6 条软链、当前最终版本 `0.1.0.0~alpha1-3`（`:358` 包版本断言；`:356` 运行时断言与 `version.h` 保持 `0.1.0.0~alpha1`，为既定设计；alpha1-2/alpha1-1/alpha2 为历史口径）、`debian/copyright` GPL-3+/GPL-2+ 与 vendor 补丁、根 `LICENSE` GPLv3 文本）与 `stage-apps-layout.sh` 的 `/opt/apps` 布局：三入口 `Exec`/`Icon`/`X-Deepin-AppID` 校验、幂等、非法输入拒绝（168 checks） |
| `tst_onboard_wrapper` | `t9-onboard` Python 包装器：参数透传、跳过自身定位系统 `onboard`、随包布局自动部署到 `$XDG_DATA_HOME/onboard/layouts`（符号链接/异常目标拒绝、资源缺失回退系统布局）、背景校验/绘制逻辑、损坏背景回退与警告、无背景时等价直接启动、补丁安装与回退 e2e（264 checks） |
| `tst_rime_deployer` | `rime_deployer` 解析与共享目录探测、`--build` 命令构造与参数校验、受保护路径拒绝、`DeployMutex`（`$XDG_STATE_HOME/t9linux/deploy.lock`，跨进程/跨线程、不锁 `userdb`/`LOCK`）、注入执行器成功/失败/超时/告警（144 checks） |
| `tst_rime_runtime` | 随包 Rime Lua 运行库：`manifest.json` 校验、文件哈希/大小/符号链接规则、`resolveBundle` 查找顺序、`deployBundled` 部署/更新/冲突拒绝/已为最新不写入/失败回滚、`ensureInstalled` 对 fcitx5 跳过与缺包告警（84 checks） |
| `tst_dependency_installer` | 包名校验（含换行注入拒绝）、缺失包建议（主树 78 checks / UOS 树 82：t9 新增 UOS/Deepin 方案包映射、显式/自动双路径、`luna_pinyin_tw`/`luna_quanpin` 别名、去重、未知 schema 跳过、无 sharedDirs/无 default.yaml 不产生方案包覆盖）、`pkexec`+`apt-get`/`dnf`/`yum` 命令构造与回退 |
| `tst_install_service` | 隔离 XDG 下的 preflight 计划、首次安装（复制方案/合并 custom patch/profile/部署/重载）、无 force 拒绝、force 更新、卸载恢复与重新部署、fcitx4 路径、提交后失败不自动回滚（保留文件并报「已保存/未生效」）、系统 `default.yaml` 未被改动（291 checks；含显式 `schema_list` 合并、0444 只读目标与源模板 POSIX mode、librime 1.4.0 schema 适配、保留注释/其它 patch 键、移除 `schema_list/+`、幂等与共享目录哈希不变断言） |
| `tst_i18n` | 语言标签规范化/选择优先级（`--lang`、`T9_LANG`、`LC_*`/`LANG`）、翻译目录候选与 `T9_SYSROOT` 映射、拒绝 cwd/源码树/相对路径、Qt 加载器启动下的 `runtimeApplicationDirectory()`、`installTranslator` 实际加载 zh_CN/en_US `.qm` 并验证翻译文本与替换/失败语义、`t9::app_identity` 名称与显示名 |
| `tst_window_platform` | 新增（t17）：DXCB 插件加载允许矩阵（`QT_QPA_PLATFORM` 空/主平台 `xcb`/显式 `offscreen`/`minimal`/`wayland`/`dxcb`）、`platformUsesNativeTitlebar`（DXCB/offscreen/minimal）、`app_identity` 前缀主题路径与 SVG 回退解析（42 checks） |

## 5. 兼容性与约束

- **C++17、CMake ≥ 3.16**；不混用 Qt5/Qt6 或 DTK5/DTK6。
- **双工具链**：CMake 按 DTK 官方兼容模板实现：Qt6 用 `Qt6::Core`/`Qt6::DBus` + `Dtk6::Core`（`Dtk6::Core` 优先，回退 `Dtk::Core`）；Qt5 用 `Qt5::Core`/`Qt5::DBus` + `Dtk::Core`。自动检测优先 Qt6/DTK6，可用 `-DT9_QT_MAJOR=5 -DT9_DTK_MAJOR=5` 显式切换；两者主版本不一致时配置直接报错。主树仅 Qt6/DTK6 实际构建验证；**Qt5/DTK5 已在 UOS 20 原机 172.16.83.128 工作树（`master-uos-v20`，`.tmp/uos-v20`）中以 `T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON` Ninja 全量构建并通过 28 项 CTest（本轮真机 7329 checks，见 `docs/verification.md` §17；历史 alpha1-3 7215 checks 见 §16.2、alpha1-2 7189 checks 见 §15、t17 收尾 7056 checks 见 §13.3）**。
- **避免 glibc > 2.28 API**：源码未使用 `std::filesystem`、`statx`、`copy_file_range` 等新接口；glibc 版本仅通过 `gnu_get_libc_version()` 只读探测。glibc 2.28 构建已在 UOS 20 原机 172.16.83.128 工作树 `.tmp/uos-v20` 验证（Qt 5.11.3、DTK 5.6.x、glibc 2.28，28/28 CTest、本轮 7329 checks，见 `docs/verification.md` §17；历史 alpha1-3 7215 checks 见 §16.2、alpha1-2 7189 checks 见 §15）；仅比 glibc 2.28 更旧的 glibc 环境未验证。
- **fcitx4 运行状态判定与真机复核**：`FcitxFramework::Fcitx4` 的路径、可执行文件与 profile 适配均有实现并在单元测试中构造命令验证；双树 `FcitxController::isRunning` 已按真实 `fcitx-remote` 语义统一（退出 0 且 stdout `0`/`1`/`2` 均运行中，`0`=未激活/关闭，仅非 0 退出码判未运行，退出 0 但空/未知输出报无法确认）。UOS 20 原机 172.16.83.128（`.tmp/uos-v20`）已复核真实 DDE 拉起 `/usr/bin/fcitx -d 2`、status 1/exit 0、`fcitx-remote -r` exit 0 与 status0 夹具（探针 `fcitx4_isRunning=true`、`t9-installer --check --json` framework pass、真实 Rime 配置哈希未变，见 `docs/verification.md` §16.1、§16.3）；主树 Deepin 25 仍无 fcitx4 运行环境，由单元测试覆盖真实桌面键入/切换未实机验收（`docs/verification.md` §7、§8、§16）。
- **不自动执行提权操作**：`DependencyInstaller` 只返回命令（`pkexec` 是否存在由环境探测确认），执行与确认由 GUI 前端负责。

## 6. 已验证与未验证清单

已验证（Deepin 25 / 本轮最终字节构建，2026-12-27；历史 alpha1-3 与 t17 收尾记录见下文及括注）：

- 统一构建（`.tmp/uos-control-center-audit/verify/deepin-build-fc03-r3`，2026-12-28，本轮最终字节 Unix Makefiles/Qt6/DTK6 `TRANSLATIONS=ON`）配置、编译与全部 **28 项 CTest** 通过（共 **7220 checks：C++ 6956 + wrapper 264**；逐项数字见 `docs/verification.md` §17.1）；报告 `.tmp/uos-control-center-audit/verify/deepin/final-report-after-fc03-r3.md`。历史 alpha1-3（`.tmp/fcitx4-fix/deepin`，7054 checks，§16.2）、alpha1-2（7028 checks，§15）、t17 收尾（6885 checks）、t5（27 项 / 6843）、t6（27 项 / 7014）及更早记录见 `docs/verification.md` §10、§12、§13。
- `cmake --install <build> --prefix <临时前缀>` 安装树验证（`tst_install_tree` 137 checks）：`bin/t9-installer`、`bin/t9-settings`、`bin/t9-onboard`、`share/t9linux/scheme/`（完整复制 `scheme/` 22 个文件：`manifest.json`、`README.md`、`default.custom.yaml` 模板与 21 个方案负载；清单 22 条目跳过模板后逐项校验 21 个普通文件）、`share/t9linux/onboard/{xiaobai-t9.onboard,xiaobai-t9.svg}`、`share/t9linux/i18n/` 4 个 `.qm`、`share/icons/hicolor/scalable/apps/` 3 个应用图标 SVG 与 `share/applications/` 3 个桌面入口完整落盘；安装后的 `t9-installer --check --json` 自动定位前缀内 `share/t9linux/{scheme,onboard}`（`ready=true`、`scheme.fileCount=21`、`framework.selected=fcitx5`），安装后的 `t9-settings --screenshot` 生成 PNG。所有写入位于 `T9_TEST_TMP` 或临时前缀。
- 安装器/控制中心不再从 cwd 或源码树自动搜索资源：仅接受 `--scheme-dir`/`--resources-dir`、`T9_INSTALLER_{SCHEME,RESOURCES}_DIR` 与安装后应用相对路径 `<appDir>/../share/t9linux/{scheme,onboard}`；`<appDir>` 经 `t9::i18n::runtimeApplicationDirectory()` 解析并在 ELF 加载器启动时回退到 `argv[0]`。翻译目录同理仅 `T9_I18N_DIR` 或 `<appDir>/../share/t9linux/i18n`。
- 静态库安装到临时前缀（`.tmp/` 下）：头文件、`libt9linux.a`、CMake 包配置完整，验证后已清理。
- 安全扫描：`include/`、`src/`、`scripts/`、`tests/`、`CMakeLists.txt` 中未出现 evdev/uinput/XRecord/XGrabKey/XTest/xdotool/ydotool/wtype/keyd/kanata/interception/xkbmap/xmodmap/`/dev/input`/hwdb 等调用或路径；仓库脚本仅 `build.sh`、`stage-apps-layout.sh`、`t9-onboard`（另 `tst_onboard_wrapper.py` 测试脚本），全量扫描 25 处命中行全部为 `docs/`/`README.md` 的禁止性说明或上游行为描述（`linux/`、`scheme/` 零命中，见 `docs/verification.md` §3.4）。
- 隔离 XDG 下的真实 `rime_deployer --build` 部署与探针验证（`KP_6`、`KP_4` keysym 输入得到 `64` 候选）、安装/卸载恢复与提交前事务原子性（提交后失败不自动回滚），见 `docs/verification.md` §4、§17；UOS 20 t11 的 probe9 验证随包 Rime Lua 运行库的 emoji、编码提示、选词记忆与短语组合全部通过（无 Lua error）。
- 已验证（UOS 20 原机 172.16.83.128 工作树 `.tmp/uos-v20` / `master-uos-v20`，本轮 t26 最终产品链路复验；历史 alpha1-3、alpha1-2、t17 收尾与 alpha1 打包记录见括注）：`T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON` Ninja 干净构建（127/127 目标）；CTest **28/28、7329 checks**（C++ 27 项 7065 + `tst_onboard_wrapper` 264；平台差异计数见 `docs/verification.md` §17.2；历史 alpha1-3 7215 checks 见 §16.2、alpha1-2 7189 checks 见 §15、t17 收尾 7056 checks 见 §13.3）；真实 DDE `/usr/bin/fcitx -d 2` + `/usr/bin/fcitx-remote` status 1/exit 0、`fcitx-remote -r` exit 0 与 PATH 前置 status0 夹具复现工单现场（探针 `fcitx4_isRunning=true`、`t9-installer --check --json` framework pass、真实 Rime 配置哈希不变，见 §16.3）；本轮 F-C08 真机对比度 5.57–19.77:1（F1 已消除）、F-C13 第二实例激活并退出 0、F-C14 精确 `WM_CLASS`；历史 alpha1-2 真机 Rime 部署事务全链路验证（T0，§15）；真桌面核验控制中心五页、安装器四页与高级选项展开、DXCB 单条标题栏、`t9-onboard` 加载用户布局并拖动 `move` 按钮；`t9-installer --check` 17 项（通过 9、提醒 4、阻塞 0、信息 4）；alpha1-3 包（t3）`cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb` 为 12,100,532 字节（SHA-256 `f6e0c20674ae4e4c9378ce616642abd7972f6f0ce70657c2c82dfa89bc7f0daf`，原机构建 + 校验 6/6），历史 alpha1-2 包（12,100,996 字节，`53200a12…41b97`）、alpha1-1 包（t8，12,086,728 字节，`4bec3dc6…d932375`）、t11 中间 alpha2 `.deb`（12,068,040 字节，`4728eeb1…4264e`）与 t3 旧规则 alpha1 包仅作历史；4 份 `.ts` 为 installer 411 条 ×2、settings 731 条 ×2（0 unfinished；本轮 t5 补齐新增字符串后的实测）；历史归档 `t9-uos-final-20261223-0015.tar.gz`（15,434,191 字节，SHA-256 `ae2860f8…5602a`）保留。UOS 20 仅按 fcitx4 栈验收（未安装/测试/提示 fcitx5）；未执行真实 `.deb` 安装/卸载，真实桌面键入/切换、真实 Onboard 弹窗/背景、真实托盘宿主渲染未实机验收；深色主题因 DTK 5.6.x `themeType` 恒为 Light 未验证、1.5× 缩放未测（1.25× 通过）；历史 F1 已由 F-C08 消除；F-C03 安装器按版本适配与 SettingsStore 版本化绑定已由 t26 真实产品链路验证（零 invalid key binding，`docs/verification.md` §17.3）。

未验证（真实桌面/实机边界与更旧 glibc 环境）：

- fcitx5 守护进程运行中的 `fcitx5-remote -r` 重载及真实桌面交互选词/切换输入法（集成验证时 fcitx5 未运行，重载按设计跳过：`reloaded=false`）；UOS 20 真桌面只核验了页面、只读 `--check` 与 Onboard 布局拖动，未做真实输入法键入/切换验收。
- Onboard 真实桌面的弹窗渲染、所有按键点击与 `gsettings` 默认布局持久化（t10 已在 UOS 真桌面验证用户布局加载与 `move` 拖动；隔离 XDG 下验证布局安装/移除、发现与卸载恢复）；`t9-onboard` 背景在真实 Onboard 窗口中的绘制效果未实机验收。
- 仅比 glibc 2.28 更旧的 glibc 环境；主树自身的 Qt5/DTK5、fcitx4 运行时与 glibc 2.28 未验证（UOS 20 原机 172.16.83.128 工作树 `.tmp/uos-v20`/`master-uos-v20` 已完成全量构建与 28/28、本轮 7329 checks，见 `docs/verification.md` §17；历史 alpha1-3 7215 checks 见 §16.2、alpha1-2 7189 checks 见 §15）；UOS 20 上的深色主题、1.5× 缩放、真实 `.deb` 安装/卸载与真实托盘宿主未验收。
