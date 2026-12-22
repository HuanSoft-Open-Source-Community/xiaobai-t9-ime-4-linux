# 一键部署安装工具（t9-installer）

`t9-installer` 是“小白 T9”在 Linux 上的原生安装向导，使用 DTK/Qt Widgets 与 C++ 实现。它把 `scheme/` Rime 方案、Onboard T9 用户布局、fcitx 用户配置与 Rime 部署串成一次可回滚的事务，**只写入当前用户目录**，绝不修改 `/usr/share/rime-data` 或 `/usr/share/onboard`。

- 已验证环境：主树为 Deepin 25（Qt 6 / DTK 6、fcitx5）；Qt5/DTK5 与 fcitx4 另在 UOS 20 的 `master-uos-v20` 工作树完成最终全量构建、26 项 CTest 与真实只读检查（见 `docs/verification.md` §7、§10.2）。
- 本文档描述的行为均可在 `linux/installer/` 源码与 `tst_installer_core` / `tst_installer_offscreen` / `tst_install_tree` 测试中核对；上游工具审计与接口实测见 `docs/tool-mapping.md`，公共核心库见 `docs/core-library.md`。

## 1. 目录与模块

```
linux/installer/
├── CMakeLists.txt
├── src/
│   ├── installer_options.{h,cpp}   # 命令行/离屏入口参数解析（含 --lang）与帮助文本
│   ├── installer_core.{h,cpp}      # 非 GUI 业务核心：资源定位、诊断项、请求构造、无显示模式
│   ├── installer_window.{h,cpp}    # 原生 DTK 主窗口（DTabBar 4 页签 + 底部状态栏）
│   └── main.cpp                    # 入口：GUI / --check / --install / --uninstall / --deps-plan / --install-deps / --screenshot / --self-test
└── tests/
    ├── installer_fixture.h         # 隔离 XDG + sysroot + 假 fcitx/rime_deployer/onboard/pkexec/apt-get 夹具
    ├── tst_installer_core.cpp      # 核心逻辑单元/流程测试（302 项检查）
    ├── tst_installer_offscreen.cpp # 真正启动 t9-installer 的离屏端到端测试（84 项检查，含 en_US 翻译覆盖）
    └── tst_install_tree.cpp        # cmake --install 前缀隔离测试：从安装树在源码树外运行 t9-installer/t9-settings，并校验翻译/图标/三个桌面入口与 t9-onboard（123 项检查）
```

`t9installer_core` 是仅依赖 Qt Core 与 `libt9linux` 的静态库，GUI 与无显示模式共用同一套诊断、请求构造与安装/卸载逻辑；`t9-installer` 链接 `t9installer_core`、`Qt::Widgets` 与 `DTK::Widget`（顶层 `linux/CMakeLists.txt` 统一选择 DTK6/Qt6 或 DTK5/Qt5）。工程不使用 Qt 的 moc/uic/rcc，全部信号连接为 C++ lambda / 成员函数指针，便于双工具链编译。

## 2. 构建与运行

```bash
# 在仓库根目录（宿主工具链可用时；沙箱内可用 .tmp/toolchain/bin/t9-* 包装器）
linux/scripts/build.sh --build-dir linux/build

# 只构建安装器与测试（含安装树隔离测试）
cmake --build linux/build --target t9-installer t9-settings tst_installer_core tst_installer_offscreen tst_install_tree

# 运行（默认启动 GUI）
./linux/build/installer/t9-installer

# 隔离 XDG 的无显示/离屏运行
export XDG_CONFIG_HOME=$PWD/.tmp/run/config XDG_DATA_HOME=$PWD/.tmp/run/data \
       XDG_STATE_HOME=$PWD/.tmp/run/state XDG_RUNTIME_DIR=$PWD/.tmp/run/runtime
./linux/build/installer/t9-installer --check --scheme-dir "$PWD/scheme" --resources-dir "$PWD/linux/resources/onboard"
QT_QPA_PLATFORM=offscreen ./linux/build/installer/t9-installer --screenshot .tmp/run/page1.png --page 1 \
       --scheme-dir "$PWD/scheme" --resources-dir "$PWD/linux/resources/onboard"
```

方案源与 Onboard 资源的查找顺序（显式参数或环境变量优先，其次为安装后应用相对路径，**不搜索当前工作目录或源码树**）。前缀安装由顶层 CMake 安装规则把方案写入 `${CMAKE_INSTALL_DATADIR}/t9linux/scheme`、Onboard 资源写入 `${CMAKE_INSTALL_DATADIR}/t9linux/onboard`（默认 `share/`），并把 `t9-installer`、`t9-settings` 装到 `<prefix>/bin`；安装后 `<appDir>/../share/t9linux/{scheme,onboard}` 命中安装前缀，不再依赖源码树。`<appDir>` 取 `applicationDirectory()`（`QCoreApplication::applicationDirPath()`；若经 `t9-run` 一类加载器启动导致程序路径为加载器，则回退解析 `argv[0]`）：

- 方案源（须含合法 `manifest.json`）：`--scheme-dir` > `$T9_INSTALLER_SCHEME_DIR` > `<appDir>/../share/t9linux/scheme`。没有 `<cwd>`、源码树或编译期源码目录候选；开发期/隔离冒烟请显式传 `--scheme-dir` 或设置 `T9_INSTALLER_SCHEME_DIR`（沙箱环境亦可 `T9_SYSROOT` 映射绝对路径）。
- Onboard 资源（须含 `xiaobai-t9.onboard` 与 `xiaobai-t9.svg`）：`--resources-dir` > `$T9_INSTALLER_RESOURCES_DIR` > `<appDir>/../share/t9linux/onboard`。同样没有 `<cwd>`、源码树或编译期源码目录候选。

候选目录去重后按顺序校验；无效目录不会阻止继续尝试后续候选；所有候选路径经 `XdgPaths::resolveSystemPath`（支持 `T9_SYSROOT`）解析。未提供任何有效候选时诊断给出阻塞项并提示用 `--scheme-dir`/`--resources-dir` 或环境变量指定。

## 3. 图形界面

主窗口继承 `Dtk::Widget::DMainWindow`（标题栏 `DTitlebar`：标题取 `app_identity::installerDisplayName()`、图标取 `installerIconName()`，隐藏标题栏菜单与主题切换菜单）。界面不使用自定义 QSS，按 DTK 原生规范组装：导航为 `DTabBar` + `QStackedWidget` 的 4 个页签；页面标题、结论、说明与提示分别使用 `DFontSizeManager` 的 T4/T5/T8/T9 角色及 `DPalette` 文字角色（TextTitle/TextWarning/TextTips/TextLively）；诊断与事务表格用 `DListView`，安装面板用 `DFrame`，高级选项折叠在 `DDrawer`，控件用 `DComboBox`、`DLineEdit`、`DPushButton`、`DSuggestButton`，确认框统一为 `DDialog`（图标随操作类型，默认按钮为“否”）。窗口默认 940×760（与 4 页离屏截图及 `docs/images/installer-page*.png` 一致）、最小 900×640；底部状态栏（`DLabel`）显示最近一次检查/操作的摘要，右下角为“打开控制中心”。

| 页签 | 内容与操作 |
| --- | --- |
| 环境检查 | 顶部结论行（状态图标 + “环境满足安装条件”/“有 N 项阻塞项，请先处理”）；只读诊断表（检查项 / 结果 / 说明，状态列为主题图标 + 文字，悬停提示完整详情与建议）；表格下方列出提醒/阻塞项的建议要点；右侧为“重新检查”与“下一步：安装”（存在阻塞项时禁用）；仅当存在缺失依赖时出现“安装缺失依赖…”。 |
| 安装 | “输入法框架”选择（自动（推荐）/ fcitx5 / fcitx4）；“将执行”摘要随当前勾选动态列出（启用 Rime 方案、配置 fcitx 用户 profile 并启用小白 T9、执行首次 Rime 部署、部署后重载输入法、安装 Onboard T9 屏幕键盘布局）及目标路径（用户 Rime 目录、fcitx profile、Onboard 布局、系统目录只读声明）；“高级选项”折叠区（`DDrawer`）内为方案源与 Onboard 资源目录（可浏览）、6 个动作开关（启用方案、配置 fcitx profile、执行 rime_deployer 部署、部署后重载输入法、安装 Onboard T9 布局、覆盖安装）；右侧“开始安装”（未就绪时禁用）。 |
| 卸载与回滚 | 列出 `$XDG_STATE_HOME/t9linux/transactions/` 中已提交的安装事务（标签 `t9linux-install`，列：事务 / 时间 / 文件数），选中后显示“将恢复事务 …：删除新增文件、还原被覆盖文件；回滚前先备份当前状态，完成后重新部署 Rime 并重载输入法。”与“卸载并回滚”。 |
| 诊断日志 | 只读显示完整环境检查文本与本次会话的操作日志（安装/卸载/依赖命令输出）；“复制诊断信息”写入剪贴板。 |

交互约束：

- 点击“开始安装”前会重新执行一次诊断；有阻塞项则切回“环境检查”并拒绝安装。
- 安装、卸载、依赖安装都会先弹出 `DDialog` 确认框，列出将写入的目录、框架与动作；默认按钮为“否”。
- 安装/卸载成功后自动刷新诊断、切到“诊断日志”并显示结果摘要；失败时弹出日志。
- 安装器只负责安装生命周期（环境与依赖预检/依赖安装、方案与 Onboard 布局安装升级与修复、fcitx profile 配置与方案启用、首次 Rime 部署与 fcitx 重载、事务回滚/卸载、安装就绪诊断）；不提供 T9 行为设置、皮肤设置、运行期输入法切换或启动 Onboard 等控制中心职责，安装完成后通过“打开控制中心”移交 `t9-settings`。未找到控制中心时在状态栏提示。
- 界面文案全部经 Qt 翻译（`Q_DECLARE_TR_FUNCTIONS` 上下文 `InstallerWindow`、`InstallerCore`、`InstallerCli`、`InstallerMain`、`AppIdentity`），随 `--lang` / `T9_LANG` / 系统语言切换（含参数错误与 `--help` 用法文本）；窗口图标、标题栏图标与对话框图标使用应用身份图标 `cn.org.huansoft.xiaobai-t9-ime.installer`（`.desktop` 与 SVG 由安装规则落到标准 XDG 目录，独立安装前缀的 `<appDir>/../share/icons` 也会加入图标主题搜索路径）。

## 4. 环境检查与诊断项

`buildDiagnostics()` 只读探测（`EnvironmentProbe` + 资源校验 + `FileTransaction` 列表），不写任何文件。诊断项按 `Pass / Warning / Blocking / Info` 分级；`installReady()` 等价于 `blockingCount() == 0`。

| 类别 | 检查项 ID | 判定要点 |
| --- | --- | --- |
| 运行环境 | `system`、`glibc` | OS/内核/架构、glibc、Qt 与 DTK 版本；glibc 低于基线给提醒 |
| 输入法框架 | `framework`、`framework-other`、`framework-selection` | 识别 fcitx5 / fcitx4 的安装与运行状态；UOS V20 只按 fcitx4 栈验收并自动选择 fcitx4（其他环境自动选择优先 fcitx5）；非 UOS 环境仅 fcitx4 时自动选择 fcitx4 并提示“fcitx4 适配仅在 UOS V20 验证，其他环境未验证”；两者皆无或显式指定不可用框架为阻塞 |
| Rime 方案 | `rime-user-dir`、`rime-shared`、`rime-deployer`、`rime-runtime`、`rime-lua`、`opencc`、`scheme-source`、`scheme-enabled` | 用户 Rime 目录（不存在为提醒，安装时创建）；共享数据目录（只读，`default.yaml` 缺失为阻塞）；`rime_deployer`（缺失阻塞）；`librime.so.1`（缺失提醒）；Lua 插件 `rime-plugins/librime-lua.so`（缺失阻塞）；`/usr/share/opencc/t2s.json`（缺失提醒）；方案源目录与 `manifest.json` 校验；用户 `default.custom.yaml` 是否已启用 `xiaobai_simp` |
| Onboard | `onboard-installed`、`onboard-resources`、`onboard-user-dir`、`onboard-layout-state` | onboard 可执行文件（缺失提醒）；`xiaobai-t9.onboard` + `xiaobai-t9.svg` 资源（缺失阻塞）；用户布局目录；`$XDG_DATA_HOME/onboard/layouts/xiaobai-t9.onboard` 是否已安装 |
| 当前输入法 | `current-input-method` | fcitx5 通过 `fcitx5-remote -n` 查询当前输入法；fcitx4 的 `fcitx-remote` 不支持 `-n`，按设计跳过并给出说明（不执行可能污染语义的参数）；仅在识别到框架且运行中时执行命令；未运行时记录“输入法守护进程未运行，无法读取当前输入法” |
| 事务 | `transactions` | 已提交安装事务数量与最近事务 |
| 依赖 | `dependencies` | 缺失的官方包清单（见下）与 `pkexec + 包管理器` 安装命令是否可构造 |

缺失依赖映射（仅在对应组件缺失时计入 `missingPackages`，顺序固定）：

| 缺失项 | Deepin 25 包名 | UOS 20 包名 |
| --- | --- | --- |
| fcitx5 | `fcitx5` | 不适用（UOS 只按 fcitx4 栈验收） |
| fcitx5-rime 插件 | `fcitx5-rime` | 不适用（UOS 不提供也不建议安装） |
| fcitx4 | `fcitx` | `fcitx` |
| fcitx4-rime 插件 | `fcitx-rime` | `fcitx-rime` |
| librime 运行库 | `librime1` | `librime1` |
| `rime_deployer` | `librime-bin` | `librime-bin` |
| Rime Lua 插件 | `librime-plugin-lua` | 不映射（默认源无此包；诊断阻塞并提示手动安装匹配版本） |
| Rime 预置配置（`default.yaml`） | `rime-prelude` | `librime-data` |
| `stroke.dict.yaml` | `rime-data-stroke` | `librime-data-stroke` |
| `essay.txt` | `rime-essay` | `librime-data` |
| OpenCC 配置 | `libopencc-data` | `libopencc2-data` |
| onboard | `onboard` | `onboard` |
| `pkexec`（依赖安装入口） | `pkexec` | `policykit-1` |

UOS 20 由 `/etc/os-release`（`ID=uos` / `VERSION_ID=20`）识别；包名映射只用于 UOS 的 fcitx4 栈，不改变 Deepin 25 的默认建议。

诊断项随环境条件出现或省略（未识别到框架时省略 Rime 组与 `current-input-method`；已存在安装事务时才出现相应提示内容），在真实隔离冒烟环境为 17 项（通过 10、提醒 3、阻塞 0、信息 4）。按 `docs/tool-mapping.md` 的审计结论，**不检查、不安装** `fcitx5-predict` 类预测插件与 `t9s2t` 语音资产（首版范围外）。缺失依赖非空且可构造命令时 `dependencies` 为提醒；命令不可构造（缺 `pkexec`、无支持的包管理器或无法确定包名）时为阻塞。

## 5. 安装、备份与回滚事务

`--install` 与 GUI“开始安装”都通过 `InstallService::preflight()` + `install()` 执行：

1. **前置校验**：解析框架（`auto`/`fcitx5`/`fcitx4`）、校验方案源（`manifest.json`、schema 合法性、清单文件存在且非符号链接）、校验 Onboard 资源（`xiaobai-t9.onboard` 与 `xiaobai-t9.svg`）、检查冲突文件（未勾选“覆盖安装”时已存在的方案文件/布局文件视为冲突并拒绝）、生成步骤计划。
2. **启用 Rime 方案**（可选）：合并用户 Rime 目录 `default.custom.yaml` 的 `patch:` 块，仅追加 `schema_list/+`（保留用户已有配置与注释），不触碰 `/usr/share/rime-data`。
3. **配置 fcitx**（可选）：按所选框架写入用户 profile（见第 6 节），将 `rime` 设为当前输入法并保留用户其他输入法与分组。
4. **复制方案文件**：将方案源文件写入用户 Rime 目录（`$XDG_DATA_HOME/fcitx5/rime` 或 `$XDG_CONFIG_HOME/fcitx/rime`）。
5. **安装 Onboard 布局**（可选）：写入 `$XDG_DATA_HOME/onboard/layouts/xiaobai-t9.onboard` 与 `xiaobai-t9.svg`，不写 `/usr/share/onboard`。
6. **提交事务**：`FileTransaction` 在首次触碰任何路径前备份原文件（新增/覆盖/删除/权限/符号链接），清单位于 `$XDG_STATE_HOME/t9linux/transactions/<id>/manifest.json`，标签 `t9linux-install`。
7. **部署 Rime**（可选）：`rime_deployer --build <用户 Rime 目录> <共享数据目录>`（共享目录须含 `default.yaml`，否则诊断阻塞）。日志分类：`duplicate word definition` 与 `Encode failure` 记为**非致命警告**；出现 `E` 级错误、schema 加载失败或非零退出码视为**真实失败**。
8. **重载输入法**（可选）：先确认输入法守护进程正在运行（判定规则见第 6 节），运行中才执行 `fcitx5-remote -r` / `fcitx-remote -r`；未运行或无法确认则跳过重载并写入结果。

**失败回滚**：第 2–8 步任一步失败，安装器回滚当前事务并返回失败原因；提交前不会留下半安装状态（注意：若 `rime_deployer` 失败，它可能在用户 Rime 目录留下 `build/` 构建产物，回滚不会删除该目录，结果警告中会提示）。**卸载/回滚**：`--uninstall [--transaction <ID>] --yes` 或 GUI 选择事务后，通过 `InstallService::uninstall()` 恢复该事务记录的所有用户目录文件（新增文件删除、覆盖文件还原、权限/符号链接按备份恢复），恢复前为当前状态再创建一个备份事务，恢复后按需重新部署并重载输入法。默认回滚最近一次已提交的安装事务。

## 6. 输入法框架适配

| 项 | fcitx5（已验证） | fcitx4（UOS 20 已验证；其他环境仅代码级兼容） |
| --- | --- | --- |
| 用户 Rime 目录 | `$XDG_DATA_HOME/fcitx5/rime` | `$XDG_CONFIG_HOME/fcitx/rime` |
| 用户 profile | `$XDG_CONFIG_HOME/fcitx5/profile` | `$XDG_CONFIG_HOME/fcitx/profile` |
| profile 写入 | 解析 `[Profile]` / `[Groups/0]`，启用 `rime` 并设为默认，保留用户组与其他输入法 | 同左（公共核心库 `profile_merge` 实现；UOS 隔离安装/卸载测试覆盖，真实桌面写入未验收） |
| 重载 / 查询 | `fcitx5-remote --check`、`fcitx5-remote -n`、`fcitx5-remote -r` | `fcitx-remote`（无参数查状态）、`fcitx-remote -r`；当前输入法查询跳过（不支持 `-n`） |
| 状态 | 自动检测 + 显式选择；缺失或未运行给提醒/阻塞 | UOS V20 自动选择并标记已验证；其他环境仅 fcitx4 时自动选择并提示未验证；缺失或未运行给提醒/阻塞 |

运行状态判定（`FcitxController::isRunning`）：

- fcitx5：执行 `fcitx5-remote --check`（使用 `XdgPaths` 环境：`T9_SYSROOT` 映射、`PATH`、`HOME`/`XDG_*`）；命令无法执行、超时或非 0 退出码不视为运行中。退出码 0 时按输出判定：`0`/`2` 需“会话总线可连”或“发现匹配的 fcitx5 进程”之一；空输出需二者之一；`1` 需二者同时成立（真实 `fcitx5-remote --check` 在会话总线可达但无 fcitx5 进程时曾输出 `1`，仅凭退出码会误判）；其他输出不视为运行中并记录原因。证据不足时 `isRunning` 返回 `false` 并带说明。
- fcitx4（UOS 20 已验证）：`fcitx-remote` 退出 0 且输出 `1`/`2` 视为运行中，`0` 视为未运行，空/未知输出给出无法确认原因；真实桌面输入/切换仍未实机验收，边界见 `docs/verification.md` §7、§8。
- `FcitxController::reload()` 自身在调用 `-r` 前先检查运行状态，未运行/无法确认时返回失败且不执行重载；`InstallService::install` 与 `uninstall`、`SettingsService::runReload`/`reloadFcitx` 在调用前还会再次确认（二次确认），避免两次确认之间状态变化。

安装器不修改 `/usr/share/rime-data/default.yaml` 或 `/usr/share/rime-data` 下任何文件（`FileTransaction::isProtectedPath` 显式拦截）；Rime 方案启用只通过用户目录 `default.custom.yaml` 的 custom patch 生效。fcitx5-rime D-Bus 接口（`org.fcitx.Fcitx.Rime1`）与 `fcitx5-remote` 的实测语义见 `docs/tool-mapping.md`。

## 7. 依赖安装入口

- `--deps-plan [--json]` 或 GUI 的“安装缺失依赖…”只构造并展示 `pkexec <包管理器> install -y [--no-install-recommends] <官方包...>` 命令：环境探测按 `apt-get` → `apt` → `dnf` → `yum` 顺序选择首个可用的包管理器，仅在 `apt-get`/`apt` 时附加 `--no-install-recommends`，以 `pkexec` 提权，**不自动执行**；无缺失依赖时命令为空且视为无需执行。
- `--install-deps --yes` 或 GUI 确认框（列出缺失包与完整命令，默认“否”）后才会调用 `pkexec`；输出写入“诊断日志”页。依赖安装只安装官方软件包，不用于任何按键映射或系统 Rime 配置修改。
- 缺少 `pkexec` 或无法确定包管理器时，诊断给阻塞项并说明原因。
- 建议包名按 Debian/Deepin 系（`apt-get`/`apt`）命名；`dnf`/`yum` 仅支持命令构造，对应发行版的包名未验证。

## 8. 命令行与离屏入口

| 用法 | 说明 | 退出码 |
| --- | --- | --- |
| `t9-installer` | 启动原生 GUI（默认） | 0 / 1（截图失败等） |
| `--check [--json] [选项]` | 只读环境检查；文本或 JSON | 0（诊断完成，即使存在阻塞；解析 `ready`/`blocking` 判定） |
| `--install --yes [--json] [选项]` | 一键部署到当前用户目录 | 0 成功；1 失败/拒绝（含未就绪）；2 被阻塞 |
| `--uninstall [--transaction ID] --yes [--json]` | 卸载并恢复最近/指定安装事务 | 0 成功；1 失败/拒绝 |
| `--deps-plan [--json] [选项]` | 只读列出缺失依赖与 pkexec 安装命令 | 0 无缺失依赖或可构造命令；2 存在缺失依赖且无法构造命令 |
| `--install-deps --yes [--json] [选项]` | 通过 pkexec 请求授权安装缺失依赖 | 0 成功/无缺失；1 失败/拒绝；2 无法构造命令 |
| `--screenshot <png> [--page 0..3] [选项]` | 离屏渲染并保存页面截图（940×760 PNG） | 0 成功；1 失败 |
| `--self-test [--screenshot <png>] [选项]` | 离屏启动窗口并自检（窗口、页签、诊断、按钮联动），不写用户目录 | 0 通过；1 失败 |
| `--help` / `--version` | 帮助 / 版本（含构建摘要） | 0 |

通用选项：`--framework <auto|fcitx5|fcitx4>`、`--scheme-dir <目录>`、`--resources-dir <目录>`、`--lang <auto|zh_CN|en_US>`、`--no-enable-schema`、`--no-configure-fcitx`、`--no-deploy`、`--no-reload`、`--no-onboard`、`--force`、`--json`、`--yes`、`--page <0..3>`、`--transaction <ID>`。`--lang` 默认 `auto`，按 `T9_LANG` > `LC_ALL`/`LC_MESSAGES`/`LANG` > `zh_CN` 选择界面语言（另实现 zh/en 常见变体规范化）；翻译文件仅从 `$T9_I18N_DIR`（绝对路径）或 `<appDir>/../share/t9linux/i18n`（即安装规则 `share/t9linux/i18n`）加载，未找到翻译时回退源语言中文。参数错误信息与 `--help` 用法文本同样遵循 `--lang`/`T9_LANG`（解析失败时会先按参数中的 `--lang` 安装翻译再输出错误）。非交互写入模式（`--install`、`--uninstall`、`--install-deps`）必须显式加 `--yes`，否则参数错误退出 2。`--json` 不能与 GUI/截图/自检模式同用；`--page` 只能与 `--screenshot` 同用；`--transaction` 只能与 `--uninstall` 同用。

`--self-test` 输出每项检查的“通过/失败”、窗口尺寸、诊断项数量、选定框架、阻塞状态、事务数量、状态栏文本，最后输出“自检通过”或“自检失败：…”。`--screenshot` 与 `--self-test --screenshot` 会先创建输出目录；离线渲染依赖 Qt `offscreen` 平台插件（沙箱中通过 `T9_INSTALLER_RUNNER` 包装器与 `QT_QPA_PLATFORM_PLUGIN_PATH` 加载宿主插件）。

## 9. 安全合规

遵循用户确认的硬约束：安装器不拦截/监听/重写/合成系统键盘事件，不使用全局键盘钩子、evdev/uinput、XRecord/XGrabKey、XTest、xdotool/ydotool/wtype、keyd/kanata/interception、udev hwdb、setxkbmap/xmodmap，不读取 `/dev/input`，不自动切换 NumLock/CapsLock，不以 root/pkexec 执行按键映射。`pkexec` 仅用于经用户明确确认的官方依赖包安装。所有文件写入限制在当前用户 XDG 目录与用户 Rime 目录：`/usr/share/rime-data` 由 `FileTransaction::isProtectedPath` 显式拦截；Onboard 布局目标固定为 `$XDG_DATA_HOME/onboard/layouts`，并拒绝与系统布局目录重叠，不写 `/usr/share/onboard`。

## 10. 兼容性与已知限制

- 主树在 Deepin 25（Qt 6.8 / DTK 6.7.52、fcitx5）全量实测通过；UOS 20（Qt 5.11.3 / DTK 5.6.16 / glibc 2.28 / fcitx4）已在 `master-uos-v20` 工作树完成最终同步、全量构建、26 项 CTest 与真实只读检查（见 `docs/verification.md` §7、§10.2），UOS 界面/诊断已清理“未验证/仅代码级”旧文案；真实 fcitx4 桌面输入/切换未实机验收。
- fcitx4 的 profile 路径/格式与重载命令按公共核心库实现；UOS 20 最终只读 `--check` 选中 fcitx4、缺失仅 `librime-data-stroke`；UOS 上未构建 `.deb`、未执行真实安装/卸载。
- 安装器不打包/编译/替换 Rime 引擎，依赖宿主已安装的 fcitx5-rime、librime、Lua 插件与 `rime_deployer`；方案源与 Onboard 资源缺失时诊断阻塞并提示用 `--scheme-dir`/`--resources-dir` 指定。
- GUI 的“打开控制中心”依赖 `t9-settings` 已构建/安装；安装器不自动启动 onboard（由用户在控制中心主动操作，符合安全约束）。
- 安装/卸载的 GUI 交互通过确认框完成；无显示/离屏自动化覆盖参数解析、诊断、安装/卸载/依赖计划与真实窗口自检，但确认框点击路径由代码审查与 `--self-test` 的按钮状态联动覆盖。

## 11. 测试与验证证据

```bash
# 构建（宿主工具链可用时）
linux/scripts/build.sh --build-dir linux/build --configure-only
cmake --build linux/build --target t9-installer tst_installer_core tst_installer_offscreen

# 安装器测试（ctest 自动注入 T9_TEST_TMP / QT_QPA_PLATFORM=offscreen / T9_INSTALLER_BIN / T9_INSTALLER_RUNNER / T9_INSTALLER_CMAKE / T9_INSTALLER_BUILD_DIR）
ctest --test-dir linux/build -R 'installer' --output-on-failure
```

- `tst_installer_core`（主树 302 项检查；UOS 20 379 项）：命令行解析与冲突选项、方案 manifest 校验、显式/环境变量/安装前缀资源定位（不依赖 cwd/源码树）、就绪/阻塞/缺失依赖诊断、fcitx4 自动选择与 UOS/非 UOS 提示、安装请求构造、`--check` 文本/JSON、`--install` 完整流程（用户 Rime 目录、`default.custom.yaml`、onboard 用户布局、profile、rime_deployer `--build`、`fcitx5-remote -r`、系统 `default.yaml` 不变）、未加 `--yes` 拒绝、`--uninstall` 恢复、`--deps-plan`/`--install-deps`（含无 pkexec 与命令构造失败）；UOS 版本另覆盖 fcitx4 不传 `-n`、UOS 包名映射与手动安装 Lua 提示。
- `tst_installer_offscreen`（84 项检查）：启动真实 `t9-installer` 可执行文件，验证 `--help`/`--version`/`--check --json`/文本检查/未加 `--yes` 拒绝/`--deps-plan --json`/4 页离屏截图/`--self-test`/隔离 XDG 下 `--install --yes --json`/安装后 `scheme-enabled` 通过/`--uninstall --yes --json` 恢复/未知选项退出 2；启用翻译构建时（`T9_TEST_TRANSLATIONS_EXPECTED`，测试经 `T9_I18N_DIR` 指向构建目录 `.qm`）另验证 `--lang en_US` 下 `--help`、`--check`、`--self-test --screenshot` 与参数错误（未知选项）均输出英文。夹具使用假 `fcitx5`、`fcitx5-remote`、`rime_deployer`、`onboard`、`pkexec`、`apt-get` 与 sysroot 映射的只读系统数据，**不触碰宿主系统**。
- `tst_install_tree`（123 项检查）：对统一构建目录执行 `cmake --install ... --prefix <隔离前缀>`，确认 `bin/t9-installer`、`bin/t9-settings`、`bin/t9-onboard`、`share/t9linux/scheme/`（完整复制 `scheme/` 的 22 个文件；`manifest.json` 列 22 项，跳过 `default.custom.yaml` 模板后 21 个负载逐项校验为普通文件非符号链接）、`share/t9linux/onboard/{xiaobai-t9.onboard,xiaobai-t9.svg}`、`share/t9linux/i18n/` 4 个 `.qm`、`share/icons/hicolor/scalable/apps/cn.org.huansoft.xiaobai-t9-ime.{installer,settings,keyboard}.svg` 与 `share/applications/cn.org.huansoft.xiaobai-t9-ime.{installer,settings,keyboard}.desktop`（含 `Exec`/`Icon`/`X-Deepin-AppID` 与 `Name[zh_CN]`/`Name[en_US]` 对齐校验；安装器/控制中心 `Exec=t9-installer`/`t9-settings`，软键盘入口 `Exec=t9-onboard --layout xiaobai-t9 --size 380x413`）落盘；随后在源码树外运行安装后的 `t9-installer --check --json`（`ready=true`、`resources.schemeDir/resourcesDir` 指向前缀 `share/t9linux/...` 且为首选候选、`scheme.fileCount=21`、`framework.selected=fcitx5`、未创建事务目录）与安装后的 `t9-settings --screenshot`（生成 PNG）。翻译运行时加载与 zh_CN/en_US 切换由 `tst_i18n` 覆盖。
- 离屏截图由测试生成在 `$T9_TEST_TMP/installer-offscreen/screenshots/`（默认 `linux/build/test-tmp/...`，已被 `.gitignore` 忽略）：`page0.png`（环境检查）、`page1.png`（安装）、`page2.png`（卸载与回滚）、`page3.png`（诊断日志）、`selftest.png`。交付截图（`docs/images/installer-page0..3.png`，940×760，DTK 原生界面）于 2026-12-22 由 t8 在隔离 XDG 夹具 `.tmp/t8-doc`（`T9_SYSROOT=/run/host/rootfs`、显式 `--scheme-dir`/`--resources-dir`、`offscreen`、假 `rime_deployer`/`fcitx5-remote`/`onboard`/`gsettings`）重新生成并逐张目检（**代理目检，非人工验收**）：环境检查页 17 项（通过 12、提醒 1、阻塞 0、信息 4）、结论行与建议要点；安装页“将执行”摘要、目标路径与“高级选项”折叠区、按钮不裁切；卸载与回滚页显示已提交事务（25 个路径）、时间与文件数；诊断日志页显示完整清单、“方案源文件…文件数: 21”与操作按钮；4 个 `DTabBar` 页签、状态栏与“打开控制中心”按钮布局正常。历史 t3 记录（21 个文件/19 个负载的旧方案清单）仅作历史，已由本轮截图替换。

当前集成验证（t8，2026-12-22，Deepin 25 宿主工具链，沙箱内经 `.tmp/toolchain/bin/t9-*` 包装器构建 `.tmp/t8-build`）：全量 CTest **26/26** 通过（6257 checks，逐项见 `docs/verification.md` §3）；安装器相关：`tst_installer_core` 302、`tst_installer_offscreen` 84、`tst_install_tree` 123、`tst_package_layout` 151（打包布局）均 PASS。隔离 XDG 夹具 `.tmp/t8-doc` 中执行 `t9-installer --install --yes` 后事务清单为 25 个路径：21 个方案负载 + `default.custom.yaml` 合并 + 2 个 Onboard 布局 + fcitx5 `profile`；`scheme.fileCount=21`，诊断页显示“方案源文件…文件数: 21”。`scheme.manifest.json` 当前为 22 个条目（含 `default.custom.yaml` 模板），可安装方案负载为 21 个；界面“文件数: 21”指可安装负载数（不是带模板的清单条目数 22）。

最终集成复验（t16，2026-12-22，`.tmp/t16-build` 与 `.tmp/t16-deb`）：在 t8 + t13/t14/t15 全部交付后重新配置、构建并通过 **26/26 CTest（6257 checks）**，安装器相关 `tst_installer_core` 302、`tst_installer_offscreen` 84、`tst_install_tree` 123、`tst_package_layout` 151 结果不变；重新打包的 `.deb` 为 11,155,600 字节（sha256 `c03bc31d…bbe9ecb`，布局与校验见 `docs/verification.md` §10 与 `docs/packaging.md` §5）；用 t16 最终构建重跑 `.tmp/t8-doc` 夹具，4 张安装器截图与 `docs/images/installer-page{0..3}.png` 哈希一致，事务仍为 25 个路径、`scheme.fileCount=21`。

UOS 20 最终复验（t9，2026-12-22，`.tmp/uos-v20` / 远端 `~/t9-uos/build-final-clean`，Qt 5.11.3 / DTK 5.6.16 / fcitx4）：`T9_BUILD_SETTINGS=ON` 干净构建与全量 CTest **26/26（6428 checks）** 通过；安装器相关 `tst_installer_core` 379、`tst_installer_offscreen` 91、`tst_install_tree` 123、`tst_package_layout` 151 均通过；真实只读 `--check` 选中 fcitx4、`selectionValid=true`、缺失仅 `librime-data-stroke`；`--help` 中英文无旧称谓语。UOS 上未构建 `.deb`、未执行真实安装/卸载（详见 `docs/verification.md` §7、§10.2）。

历史记录（一次性临时目录已清理）：t17/t18 统一回归 16/16（2038 checks、45 文件安装前缀、`scheme.fileCount=19`）；t2 回归 18/18（2804 checks）；t3 回归 18/18（2818 checks，`.tmp/t3-ctest3.log`）。以上为当时方案 19 个负载、尚无皮肤/托盘/包装器时的历史数据，不再作为当前统计。

统一构建、隔离 XDG 下安装真实 `rime_deployer` 部署到卸载恢复与失败回滚、以及交付版截图索引见 `docs/verification.md`。
