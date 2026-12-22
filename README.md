# 小白 T9 输入法（Linux）

面向 Linux 桌面（Deepin 25 实测；UOS 20 已在 `master-uos-v20` 工作树完成最终同步与全量验证，见 [`docs/verification.md`](docs/verification.md) §7、§10.4）的小白 T9 九宫格输入法：**Rime 方案负载 + 一键部署安装器 + 控制中心（含内置托盘）+ 公共核心库 + Debian 打包**。

- **不打包、不编译、不分发 Rime 引擎或运行时**：直接使用系统已有的 `fcitx5-rime` / `fcitx4-rime`、`librime`、`rime_deployer` 与 `onboard`；仓库只提供 Rime 方案负载、原生 DTK/Qt C++ 工具、脚本与公共核心库。
- **只写用户目录**：安装、配置、开关与备份恢复全部落在当前用户的 XDG 目录；不修改 `/usr/share/rime-data/default.yaml` 或 `/usr/share/rime-data` 下任何文件，不写 `/usr/share/onboard`。
- **安全合规**：项目不拦截/监听/重写/合成系统键盘事件，不使用全局键盘钩子或按键注入工具；T9 映射只由 Rime `key_binder` 与用户目录 custom patch 完成，屏幕键盘只使用 `onboard` 用户布局并由用户主动启动，详见[安全合规硬约束](#安全合规硬约束)。

> English overview: [English Overview](#english-overview)（与中文正文同步维护的摘要）。

## 交付物

| 交付物 | 位置 | 说明 |
| --- | --- | --- |
| Rime 方案负载 | `scheme/` | `manifest.json` 声明的 22 个条目（方案 1、主词典 1、导入词典 14（含 `ywz.dict.yaml`）、Lua 4（含 `xiaobai_kaomoji.lua`）、`default.custom.yaml` 模板 1；其中可安装方案负载 21 个）+ `README.md`，无引擎或二进制 |
| 一键部署安装工具 | `linux/installer/`（`t9-installer`） | DTK/Qt Widgets GUI：环境检查（就绪环境 17 项，随环境条件增减）、事务安装/备份/回滚、启用方案、配置 fcitx profile、可选 pkexec 依赖安装入口；说明见 [`docs/installer.md`](docs/installer.md) |
| 控制中心/设置 | `linux/settings/`（`t9-settings`） | DTK/Qt Widgets GUI：状态概览、完整 T9 设置、皮肤与软键盘背景、诊断与修复、关于 5 个页面，内置 SNI/DBusMenu 托盘（同进程，不新增第三程序）；离线只读模式、`--page status\|t9\|skin\|diagnose\|about` 与离屏截图；说明见 [`docs/control-center.md`](docs/control-center.md) |
| 公共核心库 | `linux/include/t9linux/`、`linux/src/`（`libt9linux.a`） | XDG 路径、环境探测、应用身份、i18n、Rime custom patch、fcitx profile、事务文件、Rime 部署、fcitx 重载、Onboard 适配（含 D-Bus 显隐/切换）、依赖命令构造；说明见 [`docs/core-library.md`](docs/core-library.md) |
| 国际化与三入口资源 | `linux/translations/`、`linux/resources/icons/`、`linux/resources/desktop/` | `t9-installer`、`t9-settings` 两套 Qt 翻译源（`zh_CN`/`en_US`，`lrelease` 编译为 `.qm`，运行时可从 `$T9_I18N_DIR` 或安装前缀 `share/t9linux/i18n` 加载，`--lang`/`T9_LANG`/系统 locale 选择）；三套应用 SVG 图标与桌面入口（`<appid>.{installer,settings,keyboard}`，`<appid>`=`cn.org.huansoft.xiaobai-t9-ime`，随 `cmake --install` 安装到 `share/icons/hicolor/scalable/apps/` 与 `share/applications/`；软键盘入口 `Exec=t9-onboard --layout xiaobai-t9 --size 380x413`，经包装器启动系统 Onboard） |
| 软键盘启动包装器 | `linux/scripts/t9-onboard`（安装为 `<prefix>/bin/t9-onboard`） | Python 3 脚本：查找真实系统 `onboard`（跳过自身）并原样透传参数；当用户设置了 `$XDG_CONFIG_HOME/t9linux/onboard-background.png` 时，在 Onboard 的键盘窗口内按圆角键盘区域绘制背景图，键帽仍由 Onboard 绘制在最上层；非法/损坏/异常时向 stderr 警告并回退到系统 `onboard`；不监听、不拦截、不合成任何键盘事件 |
| Onboard 用户布局 | `linux/resources/onboard/xiaobai-t9.{onboard,svg}` | 安装到 `$XDG_DATA_HOME/onboard/layouts/` 的 T9 屏幕键盘布局与配套 SVG（380×413，31 键：工具栏 `settings`/`hide`、顶部 `1`–`9` 候选行、九宫格/方向键区与确认键） |
| Debian 打包与 `/opt/apps` 布局 | `debian/`、`linux/scripts/stage-apps-layout.sh` | 包名 `cn.org.huansoft.xiaobai-t9-ime`，应用根 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime`；`entries/applications` 3 个 `.desktop`（installer/settings 的 `Exec` 改写为绝对路径 `/opt/apps/<appid>/files/bin/t9-*`，keyboard 为 `t9-onboard --layout xiaobai-t9 --size 380x413`）、`entries/icons` 3 个 SVG；`files/` 含二进制、`libt9linux.a`、头文件、方案/Onboard 资源、4 个 `.qm` 与 `files/share` 下的桌面入口/图标副本；`debian/links` 将 3 个桌面入口与 3 个图标分别软链到 `/usr/share/applications/` 与 `/usr/share/icons/hicolor/scalable/apps/` 供 Deepin 25/UOS 20 启动台发现；无 setuid；说明见 [`docs/packaging.md`](docs/packaging.md) |
| 构建与测试 | `linux/scripts/build.sh`、`linux/tests/`、`linux/settings/tests/`、`linux/installer/tests/` | 双工具链兼容 CMake 工程（C++17、CMake ≥ 3.16）；26 项 CTest（核心库/资源/包装器 15 项、控制中心 8 项、安装器 3 项；共 6335 checks，t16 基线为 6257），含单元、离屏 GUI、i18n、安装树、皮肤、托盘、Onboard 包装器与端到端契约测试 |
| 文档与截图 | `docs/`、`docs/images/` | 环境与方案审计、工具映射、构建与验证报告；9 张离屏 GUI 截图（安装器 4 张 940×760、控制中心 5 张 1000×780） |

上游 Windows 参考副本只放在 `.tmp/upstreams/xiaobai-t9`（`.tmp/` 已被 `.gitignore` 忽略，不参与构建、运行或测试，上游 Windows 目录保持不动）；仓库构建与运行不依赖该副本。`scheme/` 的来源与重建决策见 [`docs/rime-audit.md`](docs/rime-audit.md) 与 [`scheme/README.md`](scheme/README.md)。

## 架构与数据流

```
scheme/（Rime 方案负载） ──┐
linux/resources/onboard/ ──┤
linux/resources/{icons,desktop}/ ──┤
                           ▼
              t9-installer GUI（linux/installer）
                           │ 调用 libt9linux（InstallService / FileTransaction）
                           ▼
  用户目录：Rime 用户目录、fcitx profile、$XDG_DATA_HOME/onboard/layouts
                           │
      ┌────────────────────┼──────────────────────────────┐
      ▼                    ▼                              ▼
rime_deployer --build   fcitx5-remote -r / fcitx-remote -r   t9-onboard / onboard --layout xiaobai-t9
（系统已有二进制，       （运行中才重载）                    （仅由用户点击控制中心、托盘或桌面入口启动）
  编译方案到用户目录）
                           ▲
                           │
   t9-settings 控制中心（linux/settings，同进程内置托盘）
   状态概览 / T9 设置 / 皮肤 / 诊断与修复 / 关于
```

- 安装服务先在事务中写入并备份原文件，提交后再调用 `rime_deployer` 部署并重载输入法；任一步失败自动回滚。卸载按事务记录恢复原文件。安装器负责安装生命周期，安装完成后通过“打开控制中心”移交日常使用与个性化。
- Rime 方案启用采用用户目录 `default.custom.yaml` 的 `schema_list/+` 追加，`xiaobai_simp.custom.yaml` 只做 custom patch；**从不改写系统共享 `default.yaml`**。
- `t9-settings` 复用同一核心库：状态概览提供环境/方案/Onboard 状态与操作（打开部署安装器、启用方案、重新部署、重载/启动 fcitx、启动 Onboard、切换 `rime` 输入法、设为默认 Onboard 布局、刷新）；T9 设置页完整受管键见下；皮肤页管理 fcitx5 classicui 用户级主题（4 个内置预设与系统/用户主题、应用/副本/删除/重置/保存编辑、8 组图片、离线预览、`.t9skin` 导入导出、外部变更冲突确认与 `ReloadAddonConfig("classicui")` 重载）并在同页设置软键盘背景；诊断页离线 21 项 / 在线 23 项只读检查与 6 项修复；内置托盘与主窗口同进程。
- T9 设置页（完整）读取/写入 `xiaobai_simp.custom.yaml`：选词记忆 `xiaobai/learning`、短语组合 `xiaobai/combine`、编码提示 `translator/spelling_hints`（99/0）、超四字联想 `custom_phrase/enable_completion`、emoji `xiaobai/emoji`、颜文字 `xiaobai/kaomoji`、19 组模糊音（`speller/algebra` 整表）、7 键分隔/筛选与多一码（`speller/algebra`+`speller/delimiter`）、方向键光标/翻页（`key_binder/bindings` 整表）；`default.custom.yaml` 的 `menu/page_size`（1–9，默认 9）；以及 `bmzs.txt` 数字/拼音编码展示。合并保留用户其他 patch 键；应用前校验，事务化写入后重新部署 Rime 并在运行中时重载 fcitx，失败回滚并展示错误；恢复默认只回退受管键；离线只读。联想提示（predictor）、输入码提示、候选大小、候选方向在 Linux 无对应能力，只做说明（不写无效 patch）；语音为范围外。
- 软键盘背景：控制中心校验 PNG（≤2 MiB、单边 ≤4096 像素、仅常规文件、不跟随符号链接）并原子写入 `$XDG_CONFIG_HOME/t9linux/onboard-background.png`；`t9-onboard` 按同一规则读取并在 Onboard 窗口内绘制，清除背景后行为等价于系统 `onboard`，没有背景时直接透明启动。

输入法框架与用户目录差异（核心库按框架抽象，不硬编码 fcitx5）：

| 项目 | fcitx5（Deepin 25 实测） | fcitx4（UOS 20 最终复验） |
| --- | --- | --- |
| 用户 Rime 目录 | `$XDG_DATA_HOME/fcitx5/rime`（默认 `~/.local/share/fcitx5/rime`） | `$XDG_CONFIG_HOME/fcitx/rime`（默认 `~/.config/fcitx/rime`） |
| fcitx profile | `$XDG_CONFIG_HOME/fcitx5/profile` | `$XDG_CONFIG_HOME/fcitx/profile` |
| 重载 / 切换 / 启动 fcitx | `fcitx5-remote -r` / `fcitx5-remote -s rime` / `fcitx5 -d` | `fcitx-remote -r` / `fcitx-remote -s rime` / `fcitx -d` |
| 检测与自动选择 | 检测安装/rime 插件与运行状态；auto 选择可用框架时优先 fcitx5 | UOS 20 上 auto 选中并仅使用 fcitx4；缺失建议只列 fcitx4 栈包名；主树在 Deepin 25 无 fcitx4 运行环境 |

## 构建

要求：C++17 编译器、CMake ≥ 3.16、Qt（Core/DBus/Widgets/Gui）与 DTK Core/Widgets（按工具链二选一，**不混用**），`python3`（`tst_onboard_wrapper`，缺失时跳过该测试），以及编译翻译用的 `lrelease`（`-DT9_LRELEASE_EXECUTABLE` 可覆盖；`lupdate` 仅在显式 `t9-update-translations` 目标使用）。

```bash
# 默认：自动检测工具链（优先 Qt6/DTK6）→ 构建 → 运行全部 26 项 CTest
linux/scripts/build.sh

# 显式指定主版本与构建目录（Qt 与 DTK 主版本必须一致）
linux/scripts/build.sh --qt 6 --dtk 6 --build-dir linux/build-qt6

# 其它：只配置 / 不测试 / 测试通过后安装到指定前缀
linux/scripts/build.sh --configure-only
linux/scripts/build.sh --no-tests
linux/scripts/build.sh --install "$HOME/.local"
```

- CMake 工程按 DTK 官方兼容模板同时支持 **Qt6 + DTK6**（`Qt6::Core`/`Qt6::DBus` + `Dtk6::Core`，回退 `Dtk::Core`）与 **Qt5 + DTK5**（`Qt5::Core`/`Qt5::DBus` + `Dtk::Core`）；两端主版本不一致时配置直接报错。Qt6/DTK6 在 Deepin 25 全量验证（t8 集成构建与 t16 干净重建复验），Qt5/DTK5 在 UOS 20 最终复验（`master-uos-v20` 工作树，`.tmp/uos-v20`）中以 `T9_BUILD_SETTINGS=ON` 全量构建并通过 26 项 CTest（119/119 步、6506 checks；见 `docs/verification.md` §7、§10.4）；主树 `linux/settings` 依赖 DTK 6 Widgets 时的构建边界见 [`docs/verification.md`](docs/verification.md)。
- 构建目录只允许 `linux/build*` 或项目根 `.tmp/` 下；构建与测试不写源码树、不写系统目录。
- 受限沙箱中可通过 `T9_CMAKE`、`T9_CTEST`、`T9_CMAKE_ARGS_FILE`（逐行 CMake 参数，含编译器与 `T9_TEST_RUNNER`）调用宿主 rootfs 工具链，详见 [`docs/core-library.md`](docs/core-library.md)。
- 安装规则安装静态库 `libt9linux.a`、公共头文件、CMake 包配置（`t9linux::t9linux`）、`t9-installer` / `t9-settings` / `t9-onboard` 到 `<prefix>/bin`，`${CMAKE_INSTALL_DATADIR}/t9linux/{scheme,onboard}` 方案与 Onboard 资源、`${CMAKE_INSTALL_DATADIR}/t9linux/i18n/` 4 个 `.qm`（`T9_BUILD_TRANSLATIONS=ON` 时）、`${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps/` 3 个应用 SVG 与 `${CMAKE_INSTALL_DATADIR}/applications/` 3 个桌面入口（默认 `share/`；安装器/控制中心的 `.desktop` 仍为相对 `Exec=t9-*`，软键盘入口为 `t9-onboard --layout xiaobai-t9 --size 380x413`）。`/opt/apps` 打包布局由 `linux/scripts/stage-apps-layout.sh` 生成，见 [`docs/packaging.md`](docs/packaging.md)。安装后的安装器只按 `<appDir>/../share/t9linux/{scheme,onboard}` 相对前缀发现资源，也可用 `--scheme-dir`/`--resources-dir` 或 `T9_INSTALLER_SCHEME_DIR`/`T9_INSTALLER_RESOURCES_DIR` 指定；**不搜索 cwd 或源码树**。`T9_BUILD_SETTINGS`、`T9_BUILD_INSTALLER`、`T9_BUILD_TESTS`、`T9_BUILD_TRANSLATIONS` 选项默认开启，仅按需构建对应子目录。

## 运行与使用

```bash
# 一键部署安装工具（默认启动 GUI；其余写入模式需 --yes）
linux/build/installer/t9-installer
linux/build/installer/t9-installer --check
linux/build/installer/t9-installer --install --yes
linux/build/installer/t9-installer --uninstall --yes
linux/build/installer/t9-installer --deps-plan
linux/build/installer/t9-installer --install-deps --yes   # 经确认后才会调用 pkexec

# 控制中心（默认启动 GUI，含同进程内置托盘；--screenshot/--offline 可隔离只读运行）
linux/build/settings/t9-settings
linux/build/settings/t9-settings --offline
linux/build/settings/t9-settings --screenshot /path/status.png --page status
# --page 可选：status、t9、skin、diagnose、about（缺省 status）

# 软键盘（桌面入口等价命令；经包装器启动系统 Onboard 并应用用户背景）
linux/build/bin/t9-onboard --layout xiaobai-t9 --size 380x413
```

- 隔离验证可使用临时 `HOME`/`XDG_*` 与 `T9_SYSROOT`（将系统路径映射到只读 sysroot）；开发/隔离运行时通过 `--scheme-dir "$PWD/scheme" --resources-dir "$PWD/linux/resources/onboard"`（或 `T9_INSTALLER_SCHEME_DIR`/`T9_INSTALLER_RESOURCES_DIR`）显式指定资源，或安装到前缀后由 `<appDir>/../share/t9linux/{scheme,onboard}` 自动定位；不存在 cwd/源码树自动搜索。界面语言通过 `--lang auto|zh_CN|en_US`、`T9_LANG` 或系统 `LC_*`/`LANG` 选择，翻译来自 `$T9_I18N_DIR`（绝对路径）或安装前缀的 `share/t9linux/i18n/`。
- 完整命令行选项、退出码与诊断项见 [`docs/installer.md`](docs/installer.md) 与 [`docs/control-center.md`](docs/control-center.md)；Debian 包安装后的入口位于 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/`，桌面入口位于 `entries/applications/`，并由 `debian/links` 软链到 `/usr/share/applications/` 与 `/usr/share/icons/hicolor/scalable/apps/` 供启动台发现。

## 功能与范围

**已实现**

- 安装器：DTK 原生主界面（`DMainWindow`/`DTabBar` 4 页签：环境检查 / 安装 / 卸载与回滚 / 诊断日志，`DListView`/`DFrame`/`DDrawer`/`DDialog` 等原生控件，无自定义 QSS，中英文 i18n 与应用图标）；环境检查（就绪环境 17 项，随环境条件增减）；事务式安装（备份、原子写入、失败自动回滚、卸载恢复）；`default.custom.yaml` 安全合并；fcitx profile 合并启用 `rime` 并设为默认；调用 `rime_deployer --build <用户目录> <共享数据目录>` 部署；运行中重载；Onboard 布局安装；fcitx5/fcitx4 检测与缺失依赖建议（UOS 上仅 fcitx4 栈），只构造 `pkexec` 安装命令，需用户显式确认后才执行；离屏截图与自检。安装器仅负责安装生命周期，安装完成后通过“打开控制中心”移交 T9 设置/皮肤/运行期控制。
- 控制中心：状态概览与操作按钮（含“打开部署安装器”）；完整 T9 设置页（全部受管键，见上）；皮肤页与软键盘背景；诊断与修复（离线 21 项 / 在线 23 项，6 个修复动作，二次确认）；关于页（版本、应用身份、Qt/DTK、数据目录与安全边界）；`T9CheckBox` 原生自绘状态指示（蓝底白勾/空心框 + “已开启/已关闭”）；离线只读禁用写入与外部命令；离屏截图 `--page status|t9|skin|diagnose|about`；内置 SNI + DBusMenu 托盘（打开控制中心、启动/显示/隐藏/切换 Onboard、退出），无会话总线/无 Watcher/无宿主时静默降级。
- 公共核心库：XDG/HOME 路径与 `T9_SYSROOT` 映射、框架抽象（fcitx5/fcitx4，UOS 优先并仅使用 fcitx4）、环境探测（DTK/Qt、librime 及 Lua/octagram 插件、`rime_deployer`、fcitx、onboard、pkexec 与包管理器）、Rime custom patch 合并、profile 合并、事务文件、Rime 部署命令、fcitx 控制命令、Onboard 布局发现/启动/D-Bus 显隐封装、依赖命令构造。
- 公共基础与国际化：`t9::app_identity` 统一应用 AppID/桌面入口/图标/显示名（三套入口 `<appid>.{installer,settings,keyboard}`）；Qt 翻译提取（`t9-update-translations`）与 `lrelease` 编译、运行时 `--lang`/`T9_LANG`/locale 选择并从 `T9_I18N_DIR` 或安装前缀加载 `.qm`；4 份 `.ts` 经 `lupdate -no-obsolete` 与翻译补齐后无未完成项；全部可见字符串使用 `tr()`/UTF-8；三套应用 SVG 图标与 `.desktop` 随安装规则落盘。
- Onboard 与软键盘：31 键 T9 布局（含 9 个候选键）与 SVG 几何一一对应；`t9-onboard` 包装器读取/绘制用户背景并在无背景或异常时回退到系统 `onboard`；`tst_onboard_background` 覆盖 PNG 校验、原子替换失败保留旧文件、符号链接/超限/目录拒绝、文件 0600 与目录 0700。
- 打包：Debian 包 `cn.org.huansoft.xiaobai-t9-ime`（`0.1.0.0~alpha2-1`）与 `/opt/apps/<appid>` 标准布局，`stage-apps-layout.sh` 校验三入口 `Exec`/`Icon`/`X-Deepin-AppID` 并保持幂等；`debian/links` 安装 `/usr/share/applications/` 下 3 个桌面入口软链与 `/usr/share/icons/hicolor/scalable/apps/` 下 3 个图标软链供 Deepin 25/UOS 20 启动台发现；`.deb` 仅构建于 `.tmp/`，解包校验 `md5sums`、桌面入口、图标、软链与二进制可运行；不安装 setuid、不打包 Rime 引擎。

**范围外**

- Weasel 本体不迁移；`t9s2t` 语音识别、`ceui` 候选界面、`t9skin` 皮肤编辑器不迁移；候选窗外观由皮肤页管理 fcitx5 classicui 主题，不迁移 Weasel 配色键、不提供自绘候选窗。
- 联想提示（`predict` 插件）、输入码提示（preedit type）、候选大小/方向等 Weasel 专有键在 Linux 无对应能力，不写无效 patch，只在页面说明并引导使用 `fcitx5-configtool`；语音为范围外。
- 不自动写桌面自启动项、不自动启动 Onboard；控制中心托盘只做 Onboard 显示/隐藏/切换，不监听全局快捷键（Win+Space 等不迁移），不切换 NumLock/CapsLock，不模拟按键。
- 不替换系统 fcitx5/fcitx 配置工具；不修改系统共享方案、Onboard 系统布局或宿主包状态（依赖安装仅在用户确认后经 `pkexec` 执行）；在控制中心内选择任意其他 Onboard 布局仍由 Onboard 自身界面负责。
- 如实边界见 [`docs/tool-mapping.md`](docs/tool-mapping.md) 与 [`docs/verification.md`](docs/verification.md)。

## 安全合规硬约束

以下为项目硬约束及对应实现方式：

- **不拦截、不监听、不重写、不合成系统键盘事件**；不使用全局键盘钩子、`evdev`/`uinput`、`XRecord`/`XGrabKey`、`XTest`、`xdotool`/`ydotool`/`wtype`、`keyd`/`kanata`/`interception`、`udev hwdb`、`setxkbmap`/`xmodmap`；不读取 `/dev/input` 或任何物理设备节点；不自动切换 `NumLock`/`CapsLock`；不以 `root`/`pkexec` 做按键映射。
- **T9 按键映射**只在 Rime 方案 `key_binder`（`KP_*` keysym）与用户目录 custom patch 中声明，由 Rime 在自身输入会话内处理；不安装 udev 规则、不修改系统键盘布局、不启动后台按键守护进程。
- **屏幕键盘**只使用 `onboard` 用户布局 `xiaobai-t9`（安装到 `$XDG_DATA_HOME/onboard/layouts/`），仅由用户主动点击控制中心、托盘或桌面入口启动；`t9-onboard` 包装器只负责定位并 `exec` 系统 `onboard`、按用户背景设置在其键盘窗口内绘制背景（不改键帽/按键行为），异常时回退到系统 `onboard`；项目自身不合成或注入按键，不自动启动 onboard。布局顶部候选行的 `1`–`9` 键发送主键盘数字 keysym，由 Rime `key_binder` 在 `has_menu` 时选择候选、无候选时提交数字；原九宫格 `KP_*` 键保持不变。
- **内置托盘**与 `t9-settings` 同进程（不新增第三程序），只通过会话 D-Bus 调用 Onboard 的 `Show`/`Hide`/`ToggleVisible` 与打开控制中心，不使用任何全局热键/键盘钩子。
- **物理小键盘**：在 `NumLock` 开启状态下使用；项目不自动切 NumLock，不影响普通数字键输入。
- **提权边界**：`pkexec` 仅用于用户明确确认后的官方依赖包安装（`--install-deps --yes` 或 GUI 确认框，默认“否”）；构建与安装流程不会自动执行，绝不用于按键映射或写入系统 Rime 配置。
- **写入边界**：只写当前用户 XDG 目录与用户 Rime 目录；`FileTransaction::isProtectedPath` 显式拒绝写入 `/usr/share/rime-data` 及其 sysroot 映射；Onboard 目标固定为 `$XDG_DATA_HOME/onboard/layouts/`，不写 `/usr/share/onboard`。皮肤页只写用户 `classicui.conf`、用户主题目录与 `onboard-background.png`；`t9-onboard` 只读用户背景文件，不写任何配置。测试夹具中的 `T9_SYSROOT` 只读映射，不改宿主。
- 安全扫描结果与命中说明见 [`docs/verification.md`](docs/verification.md)：实现/脚本无禁止调用或设备读取；文档与测试中仅见否定性说明与自然语言词条。

## 兼容性矩阵

| 范围 | 环境 / 组件 | 状态 | 说明 |
| --- | --- | --- | --- |
| 构建与全部测试（主树） | Deepin 25、x86_64、Qt 6.8.0、DTK 6.7.52、glibc 2.38 | **已验证** | 26/26 CTest 通过（见 [`docs/verification.md`](docs/verification.md)）；含离屏 GUI、i18n、皮肤、托盘、Onboard 包装器、打包布局与端到端契约测试 |
| UOS 20（`master-uos-v20` 工作树 `.tmp/uos-v20`，未提交） | UOS Desktop 20 Professional、x86_64、Qt 5.11.3、DTK 5.6.16、glibc 2.28、fcitx 4.2.9 + fcitx-rime 0.3.2、librime 1.4.0、onboard 1.4.1 | **已验证（t19 最终同步复验）** | `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS=ON` 干净构建 119/119 步；CTest **26/26**（**6506 checks**，C++ 25 项 6402 + `tst_onboard_wrapper` 104；含 t17 F1 回归、`tst_settings_core` 326、`tst_package_layout` 151、`tst_install_tree`、控制中心 8 项、`tst_onboard_layout` 1107）；真实只读 `--check` 得 `active/selected=fcitx4`、`selectionValid=true`、缺失仅 `librime-data-stroke`；4 份 `.ts` 为 399/399、666/666 条（0 unfinished）；最终源码归档 `.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz`（15,434,191 字节，SHA-256 `ae2860f8…5602a`）与 `.tmp/uos-v20` 逐文件一致；未在 UOS 构建 `.deb` 或执行真实安装/卸载，边界见 §7、§8、§10.4 |
| Rime 方案部署与输入探针 | 宿主 rootfs 的 `rime_deployer`、librime 1.17.0、`librime-plugin-lua` | **已验证** | 方案受管键改动逐项隔离部署 + keysym 探针（`docs/rime-audit.md` §7.4）；完整安装/卸载历史 E2E 见 `docs/verification.md`（当时 19 个方案负载；当前 21 个） |
| fcitx5 用户目录与 profile | Deepin 25（fcitx5 已安装但验证时未运行） | **部分验证** | 用户目录/profile 合并、启用方案、部署、卸载恢复已验证；真实运行中的 `fcitx5-remote -r` 重载与桌面选词未验证（重载按设计跳过） |
| fcitx4（`$XDG_CONFIG_HOME/fcitx/rime`、`fcitx/profile`） | UOS 20（fcitx 4.2.9 + fcitx-rime） | **已验证（UOS 20）/主树未运行** | UOS 20 最终复验的真实只读 `--check` 使用 fcitx4，缺失建议仅 fcitx4 栈包；真实桌面输入/切换未实机验收；主树 Deepin 25 无 fcitx4 运行环境，路径/命令/profile 由单元测试覆盖 |
| Qt5 / DTK5 工具链 | UOS 20（Qt 5.11.3、DTK 5.6.16） | **已验证（UOS 20）/主树默认 Qt6** | UOS 20 `T9_BUILD_SETTINGS=ON` 构建与 26 项 CTest 通过；主树保留 Qt5/Qt6 与 DTK5/DTK6 不混用兼容，Qt6/DTK6 全量验证 |
| glibc ≤ 2.28 | UOS 20（glibc 2.28） | **已验证（UOS 20）** | 源码避免 `std::filesystem`、`statx`、`copy_file_range` 等新接口；UOS 20 最终构建、测试与运行验证通过 |
| Onboard 用户布局 | 宿主 rootfs 的 onboard 1.4.1.1-deepin9；UOS onboard 1.4.1.23 | **部分验证** | 布局写入/发现/卸载恢复、启动命令与 `gsettings` 设置命令构造、`LayoutLoaderSVG` 隔离加载（31 键/31 SVG 几何）已验证；真实桌面弹窗渲染与 `gsettings` 持久化未验证 |
| 软键盘背景（`t9-onboard`） | `tst_onboard_wrapper` 与 `tst_onboard_background` | **部分验证** | 包装器参数透传、真实 onboard 查找、背景校验/绘制逻辑与回退由测试覆盖；真实桌面 Onboard 窗口内的背景绘制效果未实机验收 |
| 皮肤与托盘 | fcitx5 classicui / SNI 会话 | **部分验证** | 皮肤事务/预览/导入导出/图片与背景单元测试通过；托盘在私有 `dbus-daemon` 下验证 SNI/DBusMenu/Watcher 状态；真实 fcitx5 重载与真实桌面托盘宿主未验收 |
| 依赖安装 | `pkexec` + 包管理器 | **仅命令构造** | 校验、建议包与命令构造有测试；未实际执行 pkexec/包管理器（需用户确认，不得擅改宿主）；UOS 真实 `--check` 仅只读 |
| Debian 打包 | Deepin 25 chroot、dpkg-buildpackage | **已验证（构建/解包校验）** | `.deb` 构建成功、解包校验 `md5sums`/三入口/图标/可执行运行；本机无 lintian，未做 lintian 检查；未在真实系统安装包 |

## Windows 配套工具重构映射

| 上游 Windows 工具 | Linux 落点 | 说明 |
| --- | --- | --- |
| `t9keyboard` | `onboard` 用户布局 + `t9-onboard` 包装器 + 控制中心启动 + 内置托盘显隐 | 九宫格 T9 屏幕键盘（`xiaobai-t9.onboard` + SVG，31 键含候选行）；不做键盘钩子、悬浮窗、Win+Space；显隐经 Onboard D-Bus，不监听键盘事件 |
| `numkeyboard` | Rime `key_binder`（`KP_*`）+ Onboard 适配 | 小键盘 NumLock 下的 `KP_*` 映射与翻页/退格/确认；不做硬件改键、长按/三击语音或自启提权 |
| `t9configui` | `t9-settings` 控制中心 T9 设置页 | 全部受管键（选词记忆、短语组合、编码提示、编码展示、候选数量、超四字联想、emoji、颜文字、19 组模糊音、7 键分隔/筛选、方向键光标/翻页、多一码）与恢复默认；外观类不照搬，联想提示只说明 |
| `helpme` | 控制中心“诊断与修复” | 离线 21 项 / 在线 23 项只读诊断 + 6 项修复动作；不迁移 Win+Space 监听、鼠标覆盖层与按键模拟 |
| `t9s2t`（语音） | 范围外 | 依赖 Windows 录音/键盘注入链路与在线模型，不迁移 |
| `ceui` | 不迁移 | 上游源码仅枚举 Windows 键盘布局（并非候选窗）；Linux 候选界面由 fcitx5 classicui 提供 |
| `t9skin` | 控制中心“皮肤”页 | 管理 fcitx5 classicui 用户级主题与 Onboard 背景图；不迁移 Weasel 皮肤编辑器与 `weasel.yaml` 键名 |
| Weasel 本体 / `install.nsi` | 不迁移 | 使用系统已有 fcitx5/fcitx 与 fcitx5-rime；仅保留方案与用户级配置；Debian 打包见 `docs/packaging.md` |

逐项依据与接口实测见 [`docs/tool-mapping.md`](docs/tool-mapping.md)。

## 测试与验证证据

```bash
# 构建并运行全部 26 项测试
linux/scripts/build.sh
# 或对已有构建目录
ctest --test-dir linux/build --output-on-failure
```

- 主树集成回归（t8，2026-12-22，`.tmp/t8-build`）：全量 CTest **26/26 通过**（6257 checks），逐项检查数、命令与隔离夹具见 [`docs/verification.md`](docs/verification.md) §3；新增/更新覆盖：`tst_t9_settings_page`（464 checks）、`tst_skin_store`（1009）、`tst_skin_page`（501）、`tst_onboard_background`（153）、`tst_tray`（158）、`tst_control_center_e2e`（71，真实 `t9-settings --screenshot` 5 页面 + 离线/CLI/夹具契约）、`tst_onboard_layout`（1107，31 键）、`tst_package_layout`（151）、`tst_install_tree`（123）、`tst_i18n`（105）、`tst_onboard_wrapper`（104）。
- 最终集成复验（t16，2026-12-22，`.tmp/t16-build` 与 `.tmp/t16-deb`）：在 t8 + t13/t14/t15 全部交付后重新干净配置/编译并通过 **26/26 CTest（6257 checks）**；重新打包最终 `.deb` 为 11,155,600 字节（sha256 `c03bc31d…bbe9ecb`，见 [`docs/packaging.md`](docs/packaging.md) §5）；重新执行 `lupdate` 0 新增、4 份 `.ts` 哈希未变；用最终构建重跑夹具，9 张截图 SHA-256 与 `docs/images/` 完全一致；复验记录与 UOS 20 最终同步复验见 [`docs/verification.md`](docs/verification.md) §10。
- F1 修复复验（t17，2026-12-22，`.tmp/t17-build`）：T9 设置 `speller/algebra` 的 26 字母映射由 25 字符修正为 26 字符（`kMapping = "88899944455566611112223333"`，`'z'→'3'`），消除 `xform/^z/<NUL>/` 与 `xform/z/<NUL>/`；`tst_settings_core` 新增 78 项回归（196→274 checks），覆盖 26 字母、52/54 条 xform、落盘无 NUL 与用户键保留；全新构建后 **26/26 CTest（6335 checks）**。根因与影响范围见 [`docs/verification.md`](docs/verification.md) §10.3。
- 隔离安装夹具（`.tmp/t8-doc`，隔离 XDG + 假 fcitx5-remote/rime_deployer/gsettings/onboard + `T9_SYSROOT=/run/host/rootfs`）：`t9-installer --install --yes` 事务写入 25 个路径（21 个方案负载 + `default.custom.yaml` + fcitx5 profile + 2 个 Onboard 布局）；诊断页显示“方案源文件…`文件数: 21`”；4 张安装器截图与 5 张控制中心截图均由该夹具生成（控制中心 `--offline --screenshot`）。
- 历史干净构建与隔离端到端（t14/t16/t18，详见 [`docs/verification.md`](docs/verification.md)）：隔离 XDG 下真实 `rime_deployer --build` 部署成功、`KP_6 KP_4` 探针 `preedit=[64]`、卸载恢复 23 路径、注入失败自动回滚、无总线/无 fcitx5 场景不误报、宿主 6 路径快照不变与共享 `default.yaml` 哈希未变；当时方案为 19 个负载，当前为 21 个负载（manifest 22 条目含模板），当前树未重跑该完整 E2E。
- 皮肤/软键盘/托盘（t10/t14/t6/t15）：单元与独立验证工程结果见各节；真实桌面渲染、fcitx5 重载生效与真实 SNI 宿主未实机验收。
- 文档与截图：9 张交付截图（安装器 4 张 940×760，控制中心 `settings-{status,t9,skin,diagnose,about}.png` 5 张 1000×780）由隔离 XDG 与 offscreen 生成；安装器截图经代理目检，`settings-t9.png` 由 `tst_t9_settings_page` 像素断言与截图目检，全部信息以程序逻辑为准。
- UOS 20 最终同步与复验（t9/t19，`.tmp/uos-v20` 的 `master-uos-v20` 工作树与 `.tmp/uos-transfer/`）：t9 完成主树 t8/t13/t14/t15 功能、UOS/fcitx4 适配与 4 份翻译同步；t19 同步 t17 F1（`settings_store.cpp` 26 字母映射与 78 项回归，`tst_settings_core` 248→326 checks）与 t18 F3（`debian/control` 9 项 `Recommends` 备选、`tst_package_layout` 151 checks）；Qt5/DTK5/fcitx4 下 `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS=ON` 干净构建 119/119 步、CTest **26/26（6506 checks）**（C++ 25 项 6402 + `tst_onboard_wrapper` 104），4 份 `.ts` 为 399/399、666/666 条（0 unfinished），真实只读 `--check` 选中 fcitx4、`selectionValid=true`、缺失仅 `librime-data-stroke`；最终源码归档 `.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz`（15,434,191 字节，SHA-256 `ae2860f8…5602a`）与 `.tmp/uos-v20` 逐文件一致，详见 [`docs/verification.md`](docs/verification.md) §7、§10.4。该工作树与远端 `~/t9-uos` 不随本仓库提交，未在 UOS 构建 `.deb` 或执行真实安装/卸载。
- 分支与基线：主工作树 `wip/t9-linux-polish-20261222-1717` 是 t16 集成基线并含 t17 的 F1 修复（t18 的打包依赖备选修正见 `debian/control` 与 [`docs/packaging.md`](docs/packaging.md)），主树结果仍为 **26/26 CTest / 6335 checks**；UOS 20 最终同步与复验在独立工作树 `master-uos-v20`（`.tmp/uos-v20`，HEAD `116efc5`，未提交）完成（`T9_BUILD_SETTINGS=ON`、干净构建 119/119、CTest **26/26 / 6506 checks**、真实只读 `--check` 选中 fcitx4 且缺失仅 `librime-data-stroke`，归档 `t9-uos-final-20261223-0015.tar.gz`，15,434,191 字节，SHA-256 `ae2860f8…5602a`），记录写入该工作树与本文 [`docs/verification.md`](docs/verification.md) §7、§10.4；两份工作树均保持开放，未执行 `commit`/`push`/`merge`。

## 截图

![一键部署安装工具 · 环境检查页（隔离 XDG 夹具）](docs/images/installer-page0-check.png)

![控制中心 · 状态概览（--offline 只读截图）](docs/images/settings-status.png)

其余截图：[安装页](docs/images/installer-page1-options.png) · [卸载与回滚页](docs/images/installer-page2-rollback.png) · [诊断日志页](docs/images/installer-page3-diagnostics.png) · [T9 设置页](docs/images/settings-t9.png) · [皮肤页](docs/images/settings-skin.png) · [诊断与修复页](docs/images/settings-diagnose.png) · [关于页](docs/images/settings-about.png)。

> 截图在隔离 XDG 与离屏平台下生成：安装器使用 `T9_SYSROOT=/run/host/rootfs` 与真实 `scheme/` 资源；控制中心 `--screenshot` 隐式进入离线只读模式，因此截图中“输入法运行状态/Onboard 运行状态”显示“未探测（离线模式）”，没有触碰宿主运行态。

## 已知限制与未验证项

- 主树当前仅 **Deepin 25（DTK6/Qt6、fcitx5）** 全量实测（t8 与 t16）；**Qt5/DTK5、fcitx4、glibc 2.28** 在独立工作树 `.tmp/uos-v20`（`master-uos-v20`）完成最终全量构建与 CTest（t19 最终同步后 26/26、6506 checks）；UOS 未构建 `.deb`、未执行真实安装/卸载，真实 fcitx4 桌面输入/切换与 Onboard/托盘/皮肤渲染仍未实机验收，边界见 `docs/verification.md` §7、§8。
- 真实桌面会话中的 fcitx5 运行态重载（`fcitx5-remote -r`）、桌面输入选词与输入法切换未验证（验证时 fcitx5 未运行，重载按设计跳过）。
- Onboard 在真实桌面中的弹窗渲染、点击键盘输入与 `gsettings` 默认布局持久化未实机验收；`t9-onboard` 背景在真实 Onboard 窗口内的绘制效果未实机验收；在控制中心内选择其他 Onboard 布局由 Onboard 自身界面负责。
- 皮肤页真实 fcitx5 重载（`ReloadAddonConfig("classicui")`）生效与主题在真实桌面的渲染未实机验收；托盘在真实桌面宿主中的行为仅经私有 `dbus-daemon` 验证。
- 依赖安装路径未实际执行 `pkexec`；建议包名为 Debian/Deepin/UOS 系命名，命令构造支持 `apt-get`/`apt`/`dnf`/`yum`，其他发行版包名未验证。
- Debian 包未做 lintian（本机无 lintian）与真实系统安装/卸载实测；`/opt/apps` 布局与解包校验见 `docs/packaging.md`。
- 方案数据的已知非致命告警（上游词典重复词条、emoji 编码失败、OpenCC 路径夹具差异等）与上游数据现状未擅自修改，详见 [`docs/rime-audit.md`](docs/rime-audit.md)、[`scheme/README.md`](scheme/README.md) 与 [`docs/verification.md`](docs/verification.md)。
- 范围外功能见[功能与范围](#功能与范围)。

## 文档索引

| 文档 | 内容 |
| --- | --- |
| [`docs/rime-audit.md`](docs/rime-audit.md) | Rime 方案依赖、缺失主词典重建、Linux 兼容修复与双框架路径审计 |
| [`docs/tool-mapping.md`](docs/tool-mapping.md) | Windows 配套工具审计与 Linux 重构映射、Onboard/按键/控制中心边界 |
| [`docs/core-library.md`](docs/core-library.md) | `libt9linux` 模块接口、双工具链构建、测试清单与兼容约束 |
| [`docs/installer.md`](docs/installer.md) | 一键部署安装工具的功能、CLI、事务、诊断与限制 |
| [`docs/control-center.md`](docs/control-center.md) | 控制中心页面、T9 设置、皮肤、诊断修复、内置托盘与离屏运行 |
| [`docs/skin-audit.md`](docs/skin-audit.md) | Weasel 皮肤审计、classicui 主题设置模型与 Onboard 背景映射 |
| [`docs/verification.md`](docs/verification.md) | 集成构建、全量测试、隔离端到端、回滚、宿主不变性、安全扫描与截图索引 |
| [`docs/packaging.md`](docs/packaging.md) | Debian 打包、`/opt/apps` 标准布局、依赖边界与构建核验 |
| [`scheme/README.md`](scheme/README.md) | Rime 方案负载清单、来源、重建与隔离验证记录 |

## 第三方许可与上游归属

- **上游项目**：[小白T9输入法](https://github.com/xiaobai9978/xiaobai-t9)（官网 <https://t9.xiaobai.pro/>），基于 Rime / 小狼毫（Weasel）深度定制，许可证为 **GNU GPL v3**（`LICENSE.txt`）。其本地参考副本位于 `.tmp/upstreams/xiaobai-t9`（已忽略、不随仓库分发、不参与构建），上游 Windows 目录与文件未改动。
- **`scheme/` 方案负载**：派生自上游 `output/data/` 的方案、词典、Lua 与配置，按上游 GPLv3 归属与义务提供；`xiaobai_simp.dict.yaml` 由上游发布安装包中的 `data/xiaobai.dict.yaml` 重建（仅改换行、`name` 与 `vocabulary` 字段，未臆造词条），`lua/t9_code_comment.lua` 为用户目录路径做 Linux 兼容修复，详见 [`docs/rime-audit.md`](docs/rime-audit.md) 与 [`scheme/README.md`](scheme/README.md)。
- **`linux/` 新代码**：各 `.cpp`/`.h`/`.sh` 文件头均标注 `SPDX-License-Identifier: MIT`；`linux/scripts/t9-onboard` 为 Python 3 脚本（SPDX MIT），只调用系统 Onboard。
- **未分发第三方运行时**：Rime/Weasel、librime、fcitx5/fcitx、onboard、OpenCC 及上游 Windows 安装包/二进制均不包含在本仓库中；文档提到的第三方名称、包名与链接仅用于说明与系统依赖，权利归各自所有者。

## English Overview

This repository delivers **Xiaobai T9** for Linux: a Rime scheme payload (`scheme/`), a one-click installer (`t9-installer`), a control center (`t9-settings`, five pages plus an in-process tray), a soft-keyboard launcher (`t9-onboard`), the shared static library `libt9linux`, and Debian `/opt/apps` packaging. It **does not package, build, or redistribute the Rime engine or runtime**: it reuses the system `fcitx5-rime`/`fcitx4-rime`, `librime`, `rime_deployer`, and `onboard`. All writes go to the current user's XDG directories; `/usr/share/rime-data/default.yaml`, shared scheme data, and `/usr/share/onboard` are never modified; `t9-onboard` only reads the user background file.

- **Control center**: Status (environment, scheme and Onboard state; open installer, enable scheme, redeploy Rime, reload/start fcitx, start Onboard, switch to the `rime` IM, set the default Onboard layout, refresh); complete T9 settings (learning, phrase combination, spelling hints, completion, emoji, kaomoji, 19 fuzzy-Pinyin groups, 7-key delimiter/filter, arrow-key cursor/paging, extra-code, `menu/page_size` 1–9, `bmzs.txt` code display) with transactional apply/restore defaults and offline read-only mode; skin page managing user-level fcitx5 classicui themes (4 built-in presets, apply/duplicate/delete/reset/edit, eight image groups, offline preview, `.t9skin` import/export, external-change confirmation, `ReloadAddonConfig("classicui")`) plus the Onboard background (`$XDG_CONFIG_HOME/t9linux/onboard-background.png`, ≤2 MiB, ≤4096 px per side, regular files only, no symlink following); diagnostics (21 offline / 23 online read-only checks, six repair actions, confirmation and result display); About. A SNI + DBusMenu tray runs in the same `t9-settings` process (no third program) and offers open control center, show/hide/toggle Onboard, and quit, degrading silently without a session bus/Watcher/host. `--page status|t9|skin|diagnose|about` selects the screenshot page; `--offline` makes it read-only.
- **Desktop entries and soft keyboard**: three SVG icons and three `.desktop` entries (`cn.org.huansoft.xiaobai-t9-ime.{installer,settings,keyboard}`) are installed under `share/icons/hicolor/scalable/apps/` and `share/applications/`. The `keyboard` entry launches the system Onboard user layout through the wrapper: `Exec=t9-onboard --layout xiaobai-t9 --size 380x413`; the wrapper locates the real system `onboard` (skipping itself), passes arguments through, draws the user background inside Onboard's keyboard area, and falls back to plain `onboard` on any anomaly. The layout is 380×413 with 31 keys, including a top candidate row `1`–`9` whose main-keyboard digit keysyms Rime `key_binder` uses to select candidates when a menu is open and to commit digits otherwise.
- **Build**: C++17, CMake ≥ 3.16; `linux/scripts/build.sh` auto-detects the toolchain (Qt6/DTK6 preferred) and runs all 26 CTest cases. The same CMake/source tree builds with Qt5/DTK5; Qt6/DTK6 on Deepin 25 is fully verified. UOS 20 (`master-uos-v20` worktree `.tmp/uos-v20`; Qt 5.11.3, DTK 5.6.16, glibc 2.28, fcitx 4.2.9) builds cleanly with `T9_BUILD_SETTINGS=ON` (119/119 steps) and passes **26/26 CTest cases** (6506 checks after the t19 final sync, including the t17 F1 regressions and t18 `Recommends` assertions); its read-only `--check` selects fcitx4 with `selectionValid=true` and lists only `librime-data-stroke` as missing. See [`docs/verification.md`](docs/verification.md) §7 and §10.4.
- **Safety constraints**: the project does not intercept, listen to, rewrite, or synthesize system keyboard events; it uses no global keyboard hooks, `evdev`/`uinput`, `XRecord`/`XGrabKey`, `XTest`, `xdotool`/`ydotool`/`wtype`, `keyd`/`kanata`/`interception`, `udev hwdb`, `setxkbmap`/`xmodmap`, does not read `/dev/input`, does not auto-toggle `NumLock`/`CapsLock`, and never uses root/`pkexec` for key mapping. T9 mapping exists only in Rime `key_binder` (`KP_*` keysyms) and user-directory custom patches; the on-screen keyboard is only the Onboard user layout plus the `t9-onboard` launcher, started explicitly by the user; the in-process tray only calls Onboard's D-Bus `Show`/`Hide`/`ToggleVisible`. `pkexec` is only for explicitly confirmed official dependency installation.
- **Packaging**: Debian package `cn.org.huansoft.xiaobai-t9-ime` (`0.1.0.0~alpha2-1`) staged under `/opt/apps/<appid>` with three desktop entries, three icons, `libt9linux.a`, headers, scheme/Onboard resources, four `.qm` files, and `files/share` copies. `debian/links` exposes the three desktop entries under `/usr/share/applications/` and the three icons under `/usr/share/icons/hicolor/scalable/apps/` as symlinks so the Deepin 25/UOS 20 launchers discover them. `md5sums`, desktop entry validation, and the unpacked binaries were checked; no setuid, no bundled Rime engine. `lintian` is not available locally and a real system install has not been exercised (see [`docs/packaging.md`](docs/packaging.md)).
- **Verification**: the t8 integration build passed **26/26 CTest** cases on Deepin 25, including `tst_t9_settings_page` (464), `tst_skin_store` (1009), `tst_skin_page` (501), `tst_onboard_background` (153), `tst_tray` (158), `tst_control_center_e2e` (71), `tst_onboard_layout` (1107), `tst_package_layout`, `tst_install_tree`, `tst_i18n`, and `tst_onboard_wrapper`. The isolated fixture writes 25 paths (21 scheme payloads, `default.custom.yaml`, fcitx5 profile, two Onboard files). The t16 final integration re-verification — clean build `.tmp/t16-build`, **26/26 CTest / 6257 checks**, repacked `.deb` of 11,155,600 bytes, unchanged `.ts` hashes, and nine screenshot hashes identical to `docs/images/` — is in [`docs/verification.md`](docs/verification.md) §10. The t17 fix (26-letter algebra mapping, `'z'→'3'`) added 78 regression checks to `tst_settings_core` (196→274) and re-ran the full suite on a fresh build: **26/26 CTest / 6335 checks** (`.tmp/t17-build`); the root cause is in §10.3. The UOS 20 final sync and re-verification were completed in the independent `.tmp/uos-v20` worktree (`master-uos-v20`, HEAD `116efc5`, uncommitted): `T9_BUILD_SETTINGS=ON`, clean build 119/119 steps, **26/26 CTest / 6506 checks** (25 C++ tests 6402 + `tst_onboard_wrapper` 104), four `.ts` files at 399/399 and 666/666, and a real read-only `--check` selecting fcitx4 with `selectionValid=true` and only `librime-data-stroke` missing; the final source archive `.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz` (15,434,191 bytes, SHA-256 `ae2860f8…5602a`) matches `.tmp/uos-v20` file-by-file (see §7 and §10.4, also recorded in that worktree's `docs/verification.md`). Branch baseline: the main worktree `wip/t9-linux-polish-20261222-1717` is the t16 baseline plus the t17 fix (main-tree result **26/26 / 6335 checks**); the UOS 20 final sync/re-verification record lives in the `master-uos-v20` worktree (`.tmp/uos-v20`) and in §7/§10.4 of this tree's `docs/verification.md`. Historical t14/t16/t18 clean-build and real-`rime_deployer` E2E records (23 paths under the then 19-payload scheme), host-invariance snapshots, and nine screenshots are also there.
- **Known limits**: live fcitx5 reload and desktop selection; live fcitx4 desktop input/switching; real Onboard window rendering/input/`gsettings` persistence; real skin-reload rendering; real desktop tray host; `t9-onboard` background rendering inside a live Onboard window; actual `pkexec` execution; `lintian`/real `.deb` install; and UOS `.deb` packaging (not built or installed on UOS). See [`docs/verification.md`](docs/verification.md) and [`docs/control-center.md`](docs/control-center.md).
- **Out of scope**: Weasel itself, `t9s2t` speech, `ceui` candidate UI, and the `t9skin` Weasel skin editor are not migrated (Linux manages fcitx5 classicui themes and the Onboard background instead). Prediction hints, preedit type, font size, and candidate direction have no Linux Rime target and are explained only, never written. Win+Space/global shortcuts, NumLock/CapsLock toggling, and synthetic key events are not implemented.
- **Licensing**: upstream Xiaobai T9 is GPLv3; the `scheme/` payload derives from upstream `output/data/` under GPLv3 terms; new `linux/` code is MIT (`SPDX-License-Identifier: MIT`); no third-party binaries or runtimes are redistributed.
