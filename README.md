# 小白 T9 Linux 原型（xiaobai-t9-ime-4-linux）

面向 Linux 桌面（Deepin 25 实测）的小白 T9 九宫格输入法首版原型：**方案部署器 + 配套小工具 + `scheme/` 方案文件**。

- **不打包、不编译、不分发 Rime 引擎或运行时**：直接使用系统已有的 `fcitx5-rime` / `fcitx4-rime`、`librime`、`rime_deployer` 与 `onboard`；仓库只提供 Rime 方案负载、原生 DTK/Qt C++ 工具与公共核心库。
- **只写用户目录**：安装、配置、开关与备份恢复全部落在当前用户的 XDG 目录，不修改 `/usr/share/rime-data/default.yaml` 或 `/usr/share/rime-data` 下任何文件。
- **安全合规**：项目不拦截/监听/重写/合成系统键盘事件，不使用全局键盘钩子或按键注入工具；T9 映射只由 Rime `key_binder` 与用户目录 custom patch 完成，屏幕键盘只使用 `onboard` 用户布局并由用户主动启动，详见[安全合规硬约束](#安全合规硬约束)。

> English overview: [English Overview](#english-overview)（与中文正文同步维护的摘要）。

## 首版交付物

| 交付物 | 位置 | 说明 |
| --- | --- | --- |
| Rime 方案负载 | `scheme/` | `manifest.json` 声明的 22 个文件（主方案 1/主词典 1/导入词典 14（含 `ywz.dict.yaml`）/Lua 4（含 `xiaobai_kaomoji.lua`）/custom patch 2）+ `README.md`，无引擎或二进制 |
| 一键部署安装工具 | `linux/installer/`（`t9-installer`） | DTK/Qt Widgets GUI：环境检查（就绪环境 17 项，随环境条件增减）、事务安装/备份/回滚、启用方案、配置 fcitx profile、可选 pkexec 依赖安装入口；说明见 [`docs/installer.md`](docs/installer.md) |
| 控制中心/设置 | `linux/settings/`（`t9-settings`） | DTK/Qt Widgets GUI：状态概览与操作、6 项 T9 开关、离线 21 项 / 在线 23 项诊断与 6 项修复、关于页；说明见 [`docs/control-center.md`](docs/control-center.md) |
| 公共核心库 | `linux/include/t9linux/`、`linux/src/`（`libt9linux.a`） | XDG 路径、环境探测、应用身份、i18n、Rime custom patch、fcitx profile、事务文件、Rime 部署、fcitx 重载、Onboard 适配、依赖命令构造；说明见 [`docs/core-library.md`](docs/core-library.md) |
| 国际化与双应用资源 | `linux/translations/`、`linux/resources/icons/`、`linux/resources/desktop/` | `t9-installer`、`t9-settings` 两套 Qt 翻译源（`zh_CN`/`en_US`，由 `lrelease` 编译为 `.qm`，运行时可从 `$T9_I18N_DIR` 或安装前缀 `share/t9linux/i18n` 加载，`--lang`/`T9_LANG`/系统 locale 选择）；两套应用 SVG 图标与桌面入口（`<appid>.{installer,settings}`，`<appid>`=`cn.org.huansoft.xiaobai-t9-ime`，随 `cmake --install` 安装到 `share/icons/hicolor/scalable/apps/` 与 `share/applications/`） |
| Onboard 用户布局 | `linux/resources/onboard/xiaobai-t9.{onboard,svg}` | 安装到 `$XDG_DATA_HOME/onboard/layouts/` 的 T9 屏幕键盘布局与配套 SVG |
| 构建与测试 | `linux/scripts/build.sh`、`linux/tests/` | 双工具链兼容 CMake 工程（C++17、CMake ≥ 3.16）、13 个核心库测试 + 控制中心 2 项与安装器 3 项（单元、离屏 GUI、i18n、安装树隔离）测试（共 18 项 CTest） |
| 文档与截图 | `docs/`、`docs/images/` | 环境与方案审计、工具映射、构建与验证报告、8 张真实离屏 GUI 截图 |

上游 Windows 参考副本只放在 `.tmp/upstreams/xiaobai-t9`（`/.tmp/` 已被 `.gitignore` 忽略，不参与构建、运行或测试，上游 Windows 目录保持不动）；仓库构建与运行不依赖该副本。`scheme/` 的来源与重建决策见 [`docs/rime-audit.md`](docs/rime-audit.md) 与 [`scheme/README.md`](scheme/README.md)。

## 架构与数据流

```
scheme/（Rime 方案负载） ──┐
linux/resources/onboard/ ──┤
                           ▼
              t9-installer GUI（linux/installer）
                           │ 调用 libt9linux（InstallService / FileTransaction）
                           ▼
  用户目录：Rime 用户目录、fcitx profile、$XDG_DATA_HOME/onboard/layouts
                           │
      ┌────────────────────┼─────────────────────┐
      ▼                    ▼                     ▼
rime_deployer --build   fcitx5-remote -r     onboard --layout xiaobai-t9
（系统已有二进制，      （或 fcitx-remote -r； （仅由用户在控制中心
  编译方案到用户目录）    运行中才重载）        主动点击启动）
```

- 安装服务先在事务中写入并备份原文件，提交后再调用 `rime_deployer` 部署并重载输入法；任一步失败自动回滚。卸载按事务记录恢复原文件。
- Rime 方案启用采用用户目录 `default.custom.yaml` 的 `schema_list/+` 追加，`xiaobai_simp.custom.yaml` 只做 custom patch；**从不改写系统共享 `default.yaml`**。
- `t9-settings` 复用同一核心库：状态页执行启用方案、重新部署、重载/启动 fcitx、启动 Onboard、切换 `rime` 输入法、把 `xiaobai-t9` 设为用户级默认 Onboard 布局；T9 设置页只合并 6 个受管键，恢复默认只回退这些键；诊断页只读检查并可执行明确修复动作。

输入法框架与用户目录差异（核心库按框架抽象，不硬编码 fcitx5）：

| 项目 | fcitx5（当前实测） | fcitx4（仅代码级兼容，未验证） |
| --- | --- | --- |
| 用户 Rime 目录 | `$XDG_DATA_HOME/fcitx5/rime`（默认 `~/.local/share/fcitx5/rime`） | `$XDG_CONFIG_HOME/fcitx/rime`（默认 `~/.config/fcitx/rime`） |
| fcitx profile | `$XDG_CONFIG_HOME/fcitx5/profile` | `$XDG_CONFIG_HOME/fcitx/profile` |
| 重载 / 切换 / 启动 fcitx | `fcitx5-remote -r` / `fcitx5-remote -s rime` / `fcitx5 -d` | `fcitx-remote -r` / `fcitx-remote -s rime` / `fcitx -d` |
| 检测与自动选择 | 检测安装/rime 插件与运行状态；auto 选择可用框架时优先 fcitx5 | 仅当 fcitx5 不可用且 fcitx4 可用时由 auto 选中；界面标注“未验证” |

## 构建

要求：C++17 编译器、CMake ≥ 3.16、Qt（Core/DBus）与 DTK Core（按工具链二选一，**不混用**），以及编译翻译用的 `lrelease`（Qt 工具包或 `-DT9_LRELEASE_EXECUTABLE`；`lupdate` 仅在显式 `t9-update-translations` 目标使用）。

```bash
# 默认：自动检测工具链（优先 Qt6/DTK6）→ 构建 → 运行全部 18 项 CTest
linux/scripts/build.sh

# 显式指定主版本与构建目录（Qt 与 DTK 主版本必须一致）
linux/scripts/build.sh --qt 6 --dtk 6 --build-dir linux/build-qt6

# 其它：只配置 / 不测试 / 测试通过后安装到指定前缀
linux/scripts/build.sh --configure-only
linux/scripts/build.sh --no-tests
linux/scripts/build.sh --install "$HOME/.local"
```

- CMake 工程按 DTK 官方兼容模板同时支持 **Qt6 + DTK6**（`Qt6::Core`/`Qt6::DBus` + `Dtk6::Core`，回退 `Dtk::Core`）与 **Qt5 + DTK5**（`Qt5::Core`/`Qt5::DBus` + `Dtk::Core`）；两端主版本不一致时配置直接报错。当前环境只实际构建验证了 **Qt6/DTK6**。
- 构建目录只允许 `linux/build*` 或项目根 `.tmp/` 下；构建与测试不写源码树、不写系统目录。
- 受限沙箱中可通过 `T9_CMAKE`、`T9_CTEST`、`T9_CMAKE_ARGS_FILE`（逐行 CMake 参数，含编译器与 `T9_TEST_RUNNER`）调用宿主 rootfs 工具链，详见 [`docs/core-library.md`](docs/core-library.md)。
- 安装规则安装静态库 `libt9linux.a`、公共头文件、CMake 包配置（`t9linux::t9linux`）、`t9-installer` / `t9-settings` 可执行文件到 `<prefix>/bin`，`${CMAKE_INSTALL_DATADIR}/t9linux/{scheme,onboard}` 方案与 Onboard 资源、`${CMAKE_INSTALL_DATADIR}/t9linux/i18n/` 4 个 `.qm`（`T9_BUILD_TRANSLATIONS=ON` 时）、`${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps/` 2 个应用 SVG 与 `${CMAKE_INSTALL_DATADIR}/applications/` 2 个桌面入口（默认 `share/`）。安装后的安装器只按 `<appDir>/../share/t9linux/{scheme,onboard}` 相对前缀发现资源，也可用 `--scheme-dir`/`--resources-dir` 或 `T9_INSTALLER_SCHEME_DIR`/`T9_INSTALLER_RESOURCES_DIR` 指定；**不再搜索 cwd 或源码树**（若覆盖 `CMAKE_INSTALL_DATADIR` 请显式指定）。`T9_BUILD_SETTINGS`、`T9_BUILD_INSTALLER`、`T9_BUILD_TESTS`、`T9_BUILD_TRANSLATIONS` 选项默认开启，仅按需构建对应子目录。

## 运行与使用

```bash
# 一键部署安装工具（默认启动 GUI；其余写入模式需 --yes）
linux/build/installer/t9-installer
linux/build/installer/t9-installer --check
linux/build/installer/t9-installer --install --yes
linux/build/installer/t9-installer --uninstall --yes
linux/build/installer/t9-installer --deps-plan
linux/build/installer/t9-installer --install-deps --yes   # 经确认后才会调用 pkexec

# 控制中心（默认启动 GUI；--screenshot/--offline 可隔离只读运行）
linux/build/settings/t9-settings
linux/build/settings/t9-settings --offline
linux/build/settings/t9-settings --screenshot /path/status.png --page status
```

- 隔离验证可使用临时 `HOME`/`XDG_*` 与 `T9_SYSROOT`（将系统路径映射到只读 sysroot）；开发/隔离运行时通过 `--scheme-dir "$PWD/scheme" --resources-dir "$PWD/linux/resources/onboard"`（或 `T9_INSTALLER_SCHEME_DIR`/`T9_INSTALLER_RESOURCES_DIR`）显式指定资源，或安装到前缀后由 `<appDir>/../share/t9linux/{scheme,onboard}` 自动定位；不存在 cwd/源码树自动搜索。界面语言通过 `--lang auto|zh_CN|en_US`、`T9_LANG` 或系统 `LC_*`/`LANG` 选择，翻译来自 `$T9_I18N_DIR`（绝对路径）或安装前缀的 `share/t9linux/i18n/`。
- 完整命令行选项、退出码与诊断项见 [`docs/installer.md`](docs/installer.md) 与 [`docs/control-center.md`](docs/control-center.md)。

## 首版功能与范围

**已实现**

- 安装器：DTK 原生主界面（`DMainWindow`/`DTabBar` 4 页签：环境检查 / 安装 / 卸载与回滚 / 诊断日志，`DListView`/`DFrame`/`DDrawer`/`DDialog` 等原生控件，无自定义 QSS，中英文 i18n 与应用图标）；环境检查（就绪环境 17 项，检查项随环境条件增减，部分运行态/协议项按当前环境条件出现）；事务式安装（备份、原子写入、失败自动回滚、卸载恢复）；`default.custom.yaml` 安全合并；fcitx profile 合并启用 `rime` 并设为默认；调用 `rime_deployer --build <用户目录> <共享数据目录>` 部署；输入法运行中重载；Onboard 布局安装；检测 fcitx5/fcitx4 与缺失依赖，只构造 `pkexec` 安装命令，需用户显式确认后才执行；离屏截图与自检。安装器仅负责安装生命周期，安装完成后通过“打开控制中心”移交 T9 设置/皮肤/运行期控制。
- 控制中心：状态概览与操作按钮；T9 设置 6 项（`xiaobai/learning`、`xiaobai/combine`、`translator/spelling_hints`、`custom_phrase/enable_completion`、`default.custom.yaml` 的 `menu/page_size`、`bmzs.txt` 的 1/0）；离线 21 项 / 在线 23 项诊断与 6 项修复动作；离线/只读模式；离屏截图。
- 公共核心库：XDG/HOME 路径与 `T9_SYSROOT` 映射、框架抽象（fcitx5/fcitx4）、环境探测（DTK/Qt、librime 及 Lua/octagram 插件、`rime_deployer`、fcitx、onboard、pkexec 与包管理器）、Rime custom patch 合并、profile 合并、事务文件、Rime 部署命令、fcitx 控制命令、Onboard 命令与 D-Bus 显隐封装（控制中心首版未接入显隐）、依赖命令构造。
- 公共基础与国际化：`t9::app_identity` 统一应用 AppID/桌面入口/图标/显示名；Qt 翻译提取（`t9-update-translations`）与 `lrelease` 编译、运行时 `--lang`/`T9_LANG`/locale 选择并从 `T9_I18N_DIR` 或安装前缀加载 `.qm`（`tst_i18n` 103 checks 覆盖 zh_CN/en_US）；安装器与控制中心两套应用 SVG 图标与 `.desktop` 随安装规则落盘（`tst_install_tree` 110 checks 校验）；资源查找仅限显式参数、环境变量或安装前缀相对路径。

**首版不提供 / 范围外**

- Weasel 本体不迁移；`t9s2t` 语音识别、`ceui` 候选界面、`t9skin` 皮肤编辑器不迁移；模糊音、7 键布局、多一码、方向键选词、颜文字、emoji 开关的 Rime 方案侧协议已支持（见 [`docs/rime-audit.md`](docs/rime-audit.md) §5.7），控制中心界面当前仅为首版 6 项、其余设置项随界面改造补齐；联想提示（`predict` 插件）、候选窗口外观与皮肤不在首版范围。
- 控制中心的 Onboard 显隐/切换其他布局未接入（界面只提供“启动 Onboard”与“设为默认 Onboard 布局”）；不自动写桌面自启动项。
- 不替换系统 fcitx5/fcitx 配置工具；`fcitx5-configtool` 管理的全局外观项不直接改写。
- 如实边界见 [`docs/tool-mapping.md`](docs/tool-mapping.md) 与 [`docs/verification.md`](docs/verification.md)。

## 安全合规硬约束

以下为项目硬约束及对应实现方式：

- **不拦截、不监听、不重写、不合成系统键盘事件**；不使用全局键盘钩子、`evdev`/`uinput`、`XRecord`/`XGrabKey`、`XTest`、`xdotool`/`ydotool`/`wtype`、`keyd`/`kanata`/`interception`、`udev hwdb`、`setxkbmap`/`xmodmap`；不读取 `/dev/input` 或任何物理设备节点；不自动切换 `NumLock`/`CapsLock`；不以 `root`/`pkexec` 做按键映射。
- **T9 按键映射**只在 Rime 方案 `key_binder`（`KP_*` keysym）与用户目录 custom patch 中声明，由 Rime 在自身输入会话内处理；不安装 udev 规则、不修改系统键盘布局、不启动后台按键守护进程。
- **屏幕键盘**只使用 `onboard` 用户布局 `xiaobai-t9`（安装到 `$XDG_DATA_HOME/onboard/layouts/`），仅由用户在控制中心主动点击启动（`onboard --layout xiaobai-t9 --size 380x360`）；项目自身不合成或注入按键，不自动启动 onboard。
- **物理小键盘**：在 `NumLock` 开启状态下使用；项目不自动切 NumLock，不影响普通数字键输入。
- **提权边界**：`pkexec` 仅用于用户明确确认后的官方依赖包安装（`--install-deps --yes` 或 GUI 确认框，默认“否”）；构建与安装流程不会自动执行，绝不用于按键映射或写入系统 Rime 配置。
- **写入边界**：只写当前用户 XDG 目录与用户 Rime 目录；`FileTransaction::isProtectedPath` 显式拒绝写入 `/usr/share/rime-data` 及其 sysroot 映射；Onboard 目标固定为 `$XDG_DATA_HOME/onboard/layouts/`，不写 `/usr/share/onboard`。测试夹具中的 `T9_SYSROOT` 只读映射，不改宿主。
- 安全扫描结果与命中说明见 [`docs/verification.md`](docs/verification.md) §6（实现代码无调用级命中；仅有否定性说明、词典中“钩子”一词及文档边界描述）。

## 兼容性矩阵

| 范围 | 环境 / 组件 | 状态 | 说明 |
| --- | --- | --- | --- |
| 构建与全部测试 | Deepin 25、x86_64、Qt 6.8.0、DTK 6.7.52、glibc 2.38 | **已验证** | 统一构建通过，CTest 18/18（2804 checks；t2 公共基础后）；含 i18n、离屏 GUI 截图/自检与安装树隔离测试 |
| Rime 方案部署与输入探针 | 宿主 rootfs 的 `rime_deployer`、librime 1.17.0、`librime-plugin-lua` | **已验证** | 隔离用户目录：部署成功，`KP_6 KP_4` 产生候选 `你/呢/日/米/儿`；共享 `default.yaml` 哈希未变 |
| fcitx5 用户目录与 profile | Deepin 25（fcitx5 已安装但验证时未运行） | **部分验证** | 用户目录/profile 合并、启用方案、部署、卸载恢复已验证；真实运行中的 `fcitx5-remote -r` 重载与桌面选词未验证（重载按设计跳过） |
| fcitx4（`$XDG_CONFIG_HOME/fcitx/rime`、`fcitx/profile`） | 无 fcitx4 运行环境 | **仅代码级兼容** | 路径/命令/profile 适配有实现与单元测试，未在 fcitx4 环境验证；建议包名仅 Debian 系设计 |
| Qt5 / DTK5 工具链 | 未安装旧工具链 | **仅代码级兼容** | CMake 与源码保留兼容设计（不混用 Qt5/Qt6、DTK5/DTK6），未构建验证 |
| glibc ≤ 2.28 | 未在旧 glibc 构建 | **仅代码级兼容** | 避免 `std::filesystem`、`statx`、`copy_file_range` 等新接口；`gnu_get_libc_version()` 仅只读探测；未在 2.28 验证 |
| Onboard 用户布局 | 宿主 rootfs 的 onboard 1.4.1.1-deepin9 | **部分验证** | 布局写入/发现/卸载恢复、启动命令与 `gsettings` 设置命令构造已验证；真实桌面弹窗渲染与 `gsettings` 持久化未验证 |
| 依赖安装 | `pkexec` + 包管理器 | **仅命令构造** | 校验、建议包与命令构造有测试；未实际执行 pkexec/包管理器（需用户确认，不得擅改宿主） |

## Windows 配套工具重构映射

| 上游 Windows 工具 | Linux 首版落点 | 说明 |
| --- | --- | --- |
| `t9keyboard` | `onboard` 用户布局 + 控制中心启动 | 九宫格 T9 屏幕键盘（`xiaobai-t9.onboard` + SVG）；不做键盘钩子、悬浮窗与托盘 |
| `numkeyboard` | Rime `key_binder`（`KP_*`）+ Onboard 适配 | 小键盘 NumLock 下的 `KP_*` 映射与翻页/退格/确认；不做硬件改键、长按/三击语音或自启提权 |
| `t9configui` | `t9-settings` 控制中心 | 首版 6 项设置与恢复默认；模糊音/7 键/多一码/方向键/颜文字/emoji 的方案侧受管键协议见 `docs/rime-audit.md` §5.7，控制中心完整设置项随界面改造补齐；外观类不照搬 |
| `helpme` | 控制中心“诊断与修复” | 离线 21 项 / 在线 23 项只读诊断 + 6 项修复动作；不迁移 Win+Space 监听、鼠标覆盖层与按键模拟 |
| `t9s2t`（语音） | 首版范围外 | 依赖 Windows 录音/键盘注入链路与在线模型，不迁移 |
| `ceui` | 不迁移 | 上游源码仅枚举 Windows 键盘布局（并非候选窗）；Linux 候选界面由 fcitx5 classicui 提供 |
| `t9skin` | 首版范围外 | Weasel 皮肤编辑器不迁移 |
| Weasel 本体 / `install.nsi` | 不迁移 | 使用系统已有 fcitx5/fcitx 与 fcitx5-rime；仅保留方案与用户级配置 |

逐项依据与接口实测见 [`docs/tool-mapping.md`](docs/tool-mapping.md)。

## 测试与验证证据

```bash
# 构建并运行全部 18 项测试
linux/scripts/build.sh
# 或对已有构建目录
ctest --test-dir linux/build --output-on-failure
```

- 最新回归（t3 安装器界面重做后，2026-12-22，`.tmp/t3-test-build`）：CTest **18/18 通过**（48.87 s，逐项合计 **2818** checks，`100% tests passed, 0 tests failed out of 18`，日志 `.tmp/t3-ctest3.log`）；`tst_installer_core` 302、`tst_installer_offscreen` 84（新增 `--lang en_US` 下 `--help`/`--check`/`--self-test` 与参数错误的端到端英文断言）、`tst_install_tree` 110 checks PASS；安装器 `.ts` 经 `lupdate -no-obsolete -locations none` 覆盖全部界面/命令行文案（中英文 0 未完成项）；4 张 940×760 交付截图由隔离夹具 `.tmp/t3-doc` 重新生成并代理目检，见 `docs/installer.md` §11。其余测试检查数 61/87/112/118/166/93/140/58/620/117/44/240/103/182/181。未修改宿主 `/usr/share`，未做 git 写操作。
- t2 公共基础回归（2026-12-22，`.tmp/t2-build`）：CTest **18/18 通过**（最终复跑 36.65 s，首跑 65.89 s，逐项合计 **2804** checks，`100% tests passed, 0 tests failed out of 18`）；新增 `tst_i18n` 103 checks PASS，`tst_installer_core` 302 checks PASS（显式/环境变量/安装前缀候选、拒绝 cwd 自动发现）、`tst_install_tree` 110 checks PASS（安装树含 4 个 `.qm`、2 个应用 SVG、2 个 `.desktop` 与 `Exec`/`Icon`/`X-Deepin-AppID` 校验），`tst_onboard_layout` 620 checks、`tst_settings_core` 182、`tst_settings_ui` 181 均 PASS；其余核心库测试检查数 61/87/112/118/166/93/140/58/117/44/240（`tst_fcitx_controller` 140）。手工 `cmake --install .tmp/t2-build --prefix .tmp/t2-install-check` 确认新资源落盘；`t9-installer --lang en_US --help` 与 `t9-settings --lang en_US --help`（隔离 `T9_I18N_DIR=<build>/translations`）输出英文帮助。
- 历史干净构建与回归（t2 之前，保留为历史记录）：t17 复验（承接 t16 整改，`linux/scripts/build.sh --build-dir .tmp/repair2-build`）CTest **16/16 通过**（49.43 s，日志 `.tmp/repair2-build.log`；16 项共 **2038** 个检查项）；t18 二次独立复审（干净构建 `.tmp/t18-build`）重新 configure/build 并复测 CTest **16/16 通过**（46.55 s，`.tmp/t18-logs/ctest.log`，自解析 `.tmp/t18-build/Testing/Temporary/LastTest.log` 16 项合计同为 **2038** checks）；当时各测试检查数：11 个核心库测试 61/87/112/118/166/93/140/58/117/44/240，`tst_settings_core` 182、`tst_settings_ui` 181、`tst_installer_core` 300、`tst_installer_offscreen` 70、`tst_install_tree` 69（R7 曾误记总数为 2043，整改见 `docs/verification.md`）。R8 移除了 Qt 5.14+ 的 `Qt::SkipEmptyParts` 并改为 Qt 5.12 可用的默认 `split` 后手动跳过空项；t17 仅将 `linux/src/fcitx_controller.cpp:122` 兼容性注释中的枚举名改为不带 `Qt::` 前缀的说明文字（无行为变化），当前仅用 Qt 6.8.0 构建验证，Qt5/Qt 5.12 未实际编译。
- 隔离端到端（t14，`.tmp/repair-prefix` 安装前缀、`.tmp/repair-e2e` 等临时 `XDG_*`、`T9_SYSROOT=/run/host/rootfs`、`dbus-run-session`）：`t9-installer --install --yes` 事务 `20261221-143122-f35fb00e` 写入 23 个路径（19 个方案文件、合并后的 `default.custom.yaml`、2 个 Onboard 布局与 fcitx profile），真实 `rime_deployer --build` 成功，`KP_6 KP_4` 探针得到 `preedit=[64]` 与 7 个候选（`你/呢/日/米/兒/迷/擬`）；`--uninstall --yes` 后 23 个路径字节级恢复。注入部署器失败时自动回滚（`.tmp/repair-rollback`，`rolledBack=true`，原配置字节一致）；未重载 fcitx 的场景未宣称重载成功。
- 安装前缀与无总线复验（t16）：`cmake --install .tmp/repair2-build --prefix .tmp/repair2-prefix` 落盘 45 个文件（含 22 个方案文件与 2 个 Onboard 资源，副本与 `scheme/` diff 为空）；源码树外经 `t9-run` 运行前缀 `t9-installer --check --json` 得 `ready=true`（通过 10、提醒 3、阻塞 0、信息 4）、`scheme.fileCount=19`、`schemeDir`/`resourcesDir` 均指向前缀且为首选，`--self-test` 输出“自检通过”。无总线且无 fcitx5 进程夹具（`.tmp/repair2-run/nobus`）下 `--check` 与 `--install` 退出 0，事务 `20261221-161740-ab6a5bbb`、`deployed=true`、`reloaded=false`、23 路径并告警“fcitx 未在运行，已跳过重载”，未误报运行中。
- 宿主不变性：6 个受检路径（`~/.config/fcitx5`、`~/.local/share/fcitx5`、`/run/host/rootfs/usr/share/{rime-data,onboard}` 4 个存在，`~/.config/onboard`、`~/.local/share/onboard` 记录为 MISSING）安装前后均 251 行快照、排序后 diff 为空；`/usr/share/rime-data/default.yaml` SHA-256 保持 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`（size 1365、mtime/ctime 等 stat 不变），未被修改；t16 只读复核哈希与 stat 一致，8 张交付截图 SHA-256 未变；t18 独立复审复核 6 路径快照均 18036 字节、`host-final.diff` 0 字节，`default.yaml` 哈希/stat 与 8 张截图哈希均未变。
- t18 二次独立复审（最终 verdict=pass）：`.tmp/t18-build` 干净构建后，`cmake --install` 落盘 45 文件到 `.tmp/t18-prefix`（方案与 onboard 副本 diff 0），源码树外 `--check --json` 得 `ready=true`（通过 11、提醒 2、阻塞 0、信息 4）、`scheme.fileCount=19`；隔离 XDG（无会话总线/无 fcitx5）下 `--install --yes --json` 事务 `20261221-171341-fb15c675` 写入 23 路径、`deployed=true`、`reloaded=false`，真实部署器探针 `KP_6 KP_4` 得 `preedit=[64]`（5 个候选），`--uninstall --yes` 恢复 23 路径且用户配置逐字节还原；失败注入回滚 `rolledBack=true`、`writtenPaths=[]`、原 3 文件 SHA-256 一致；`--self-test` 输出“自检通过”。证据 `.tmp/t18-logs/`、`.tmp/t18-run/logs/`、`.tmp/t18-rollback/logs/`，详见 [`docs/verification.md`](docs/verification.md) §3.5。R7/R8 已关闭，R1–R6 无回归；Qt5/DTK5 等未验证边界保留（见下）。
- 完整日志、环境与限制见 [`docs/verification.md`](docs/verification.md)。

代表性真实截图（全部 8 张见 [`docs/verification.md`](docs/verification.md) §7）：

![一键部署安装工具 · 环境检查页（隔离 XDG 夹具）](docs/images/installer-page0-check.png)

![控制中心 · 状态概览（--offline 只读截图）](docs/images/settings-status.png)

其余截图：[安装页](docs/images/installer-page1-options.png) · [卸载与回滚页](docs/images/installer-page2-rollback.png) · [诊断日志页](docs/images/installer-page3-diagnostics.png) · [T9 设置页](docs/images/settings-t9.png) · [诊断与修复页](docs/images/settings-diagnose.png) · [关于页](docs/images/settings-about.png)。

> 截图在隔离 XDG 与离屏平台下生成：安装器使用 `T9_SYSROOT=/run/host/rootfs` 与真实 `scheme/` 资源；控制中心 `--screenshot` 隐式进入离线只读模式，因此截图中“输入法运行状态/Onboard 运行状态”显示“未探测（离线模式）”，没有触碰宿主运行态。

## 已知限制与未验证项

- 当前仅 **Deepin 25（DTK6/Qt6、fcitx5）** 实测；**DTK5/Qt5、fcitx4、glibc 2.28 未验证**，不作已验证声明。
- 真实桌面会话中的 fcitx5 运行态重载（`fcitx5-remote -r`）、桌面输入选词与输入法切换未验证（验证时 fcitx5 未运行，重载按设计跳过）。
- Onboard 在真实桌面中的弹窗渲染、点击键盘输入与 `gsettings` 默认布局持久化未实机验收；控制中心未接入 Onboard 显隐与其他布局切换。
- 依赖安装路径未实际执行 `pkexec`；建议包名为 Debian/Deepin 系命名，命令构造支持 `apt-get`/`apt`/`dnf`/`yum`，其他发行版包名未验证。
- 方案数据的已知非致命告警（上游词典重复词条、emoji 编码失败、OpenCC 路径夹具差异等）与上游数据现状未擅自修改，详见 [`docs/rime-audit.md`](docs/rime-audit.md)、[`scheme/README.md`](scheme/README.md) 与 [`docs/verification.md`](docs/verification.md)。
- 首版范围外功能见[首版功能与范围](#首版功能与范围)。

## 文档索引

| 文档 | 内容 |
| --- | --- |
| [`docs/rime-audit.md`](docs/rime-audit.md) | Rime 方案依赖、缺失主词典重建、Linux 兼容修复与双框架路径审计 |
| [`docs/tool-mapping.md`](docs/tool-mapping.md) | Windows 配套工具审计与 Linux 重构映射、Onboard/按键/控制中心边界 |
| [`docs/core-library.md`](docs/core-library.md) | `libt9linux` 模块接口、双工具链构建、测试清单与兼容约束 |
| [`docs/installer.md`](docs/installer.md) | 一键部署安装工具的功能、CLI、事务、诊断与限制 |
| [`docs/control-center.md`](docs/control-center.md) | 控制中心页面、T9 设置项、诊断修复与离屏运行 |
| [`docs/verification.md`](docs/verification.md) | 集成构建、隔离端到端、回滚、宿主不变性、安全扫描与截图索引 |
| [`scheme/README.md`](scheme/README.md) | Rime 方案负载清单、来源、重建与隔离验证记录 |

## 第三方许可与上游归属

- **上游项目**：[小白T9输入法](https://github.com/xiaobai9978/xiaobai-t9)（官网 <https://t9.xiaobai.pro/>），基于 Rime / 小狼毫（Weasel）深度定制，许可证为 **GNU GPL v3**（`LICENSE.txt`）。其本地参考副本位于 `.tmp/upstreams/xiaobai-t9`（已忽略、不随仓库分发、不参与构建），上游 Windows 目录与文件未改动。
- **`scheme/` 方案负载**：派生自上游 `output/data/` 的方案、词典、Lua 与配置，按上游 GPLv3 归属与义务提供；`xiaobai_simp.dict.yaml` 由上游发布安装包中的 `data/xiaobai.dict.yaml` 重建（仅改换行、`name` 与 `vocabulary` 字段，未臆造词条），`lua/t9_code_comment.lua` 为用户目录路径做 Linux 兼容修复，详见 [`docs/rime-audit.md`](docs/rime-audit.md) 与 [`scheme/README.md`](scheme/README.md)。
- **`linux/` 新代码**：各 `.cpp`/`.h`/`.sh` 文件头均标注 `SPDX-License-Identifier: MIT`。
- **未分发第三方运行时**：Rime/Weasel、librime、fcitx5/fcitx、onboard、OpenCC 及上游 Windows 安装包/二进制均不包含在本仓库中；文档提到的第三方名称、包名与链接仅用于说明与系统依赖，权利归各自所有者。

## English Overview

This repository delivers the first Linux prototype of **Xiaobai T9**: a Rime scheme payload (`scheme/`) plus native DTK/Qt C++ tools (`linux/installer/t9-installer`, `linux/settings/t9-settings`, shared static library `libt9linux`). It **does not package, build, or redistribute the Rime engine or runtime**: it reuses the system `fcitx5-rime`/`fcitx4-rime`, `librime`, `rime_deployer`, and `onboard`. All writes go to the current user's XDG directories; `/usr/share/rime-data/default.yaml` and other system files are never modified.

- **Build**: C++17, CMake ≥ 3.16; `linux/scripts/build.sh` auto-detects the toolchain (Qt6/DTK6 preferred) and runs all tests. The CMake/source layout keeps Qt5/DTK5 compatibility without mixing Qt5/Qt6 or DTK5/DTK6, but only **Qt6/DTK6 on Deepin 25** has been built and verified; **Qt5/DTK5, fcitx4, and glibc ≤ 2.28 are unverified** (code-level compatibility only).
- **Safety constraints**: the project does not intercept, listen to, rewrite, or synthesize system keyboard events; it uses no global keyboard hooks, `evdev`/`uinput`, `XRecord`/`XGrabKey`, `XTest`, `xdotool`/`ydotool`/`wtype`, `keyd`/`kanata`/`interception`, `udev hwdb`, `setxkbmap`/`xmodmap`, does not read `/dev/input`, does not auto-toggle `NumLock`/`CapsLock`, and never uses root/`pkexec` for key mapping. T9 mapping exists only in Rime `key_binder` (`KP_*` keysyms) and user-directory custom patches; the on-screen keyboard is only the Onboard user layout (`$XDG_DATA_HOME/onboard/layouts/xiaobai-t9.*`), started explicitly by the user. The physical numpad is used with NumLock on. `pkexec` is only for explicitly confirmed official dependency installation.
- **Verification**: latest regression after the t2 foundation work (2026-12-22, `.tmp/t2-build`): CTest **18/18 passed** (final re-run 36.65 s, first run 65.89 s, **2804** checks) including the new `tst_i18n` (103 checks), `tst_installer_core` (302 checks), `tst_install_tree` (110 checks; installed tree now carries 4 `.qm` files, 2 app SVGs, and 2 `.desktop` entries), plus unchanged `tst_settings_core` 182 and `tst_settings_ui` 181; both apps' `--lang en_US --help` output was verified with an isolated `T9_I18N_DIR`. Historical clean-build/review records (t17/t18, 16/16, 2038 checks, 45-file prefix) remain documented in [`docs/verification.md`](docs/verification.md) and the detailed bullets above. Qt5/DTK5, fcitx4, and glibc ≤ 2.28 remain unbuilt/unverified.
- **Out of scope**: Weasel itself, `t9s2t` speech, `ceui` candidate UI, and `t9skin` skins are not migrated. The Rime scheme protocol for fuzzy Pinyin, 7-key layout, extra-code/arrow-key options, kaomoji, and emoji toggles is implemented and verified (see `docs/rime-audit.md` §5.7); the control center UI currently exposes only the initial 6 settings, with the remaining managed keys to be wired in during the UI polish round. Prediction hints and candidate-window appearance remain out of scope. See [`docs/tool-mapping.md`](docs/tool-mapping.md).
- **Licensing**: upstream Xiaobai T9 is GPLv3; the `scheme/` payload derives from upstream `output/data/` under GPLv3 terms; new `linux/` code is MIT (`SPDX-License-Identifier: MIT`); no third-party binaries or runtimes are redistributed.
