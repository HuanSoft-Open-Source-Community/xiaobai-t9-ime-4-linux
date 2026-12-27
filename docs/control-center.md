# 小白 T9 控制中心（Linux）

控制中心是上游 Windows 配套工具 `t9configui` 与 `helpme` 的 Linux 重构，使用 DTK 原生 Widgets 与 C++ 编写，位于 `linux/settings/`，可执行文件名为 `t9-settings`。它承担日常使用与个性化（状态、T9 设置、皮肤、软键盘背景、诊断修复、关于），安装生命周期由 `t9-installer` 负责（见 `docs/installer.md`）；内置的 StatusNotifierItem/DBusMenu 托盘与控制中心同进程，不新增第三个程序。控制中心只通过公共核心库（`linux/include/t9linux/`）操作用户 XDG 目录与 fcitx / Rime / Onboard 的公开接口，不修改系统文件，不注入或拦截键盘事件。工具映射依据见 `docs/tool-mapping.md`。

## 交付物

| 路径 | 用途 |
| --- | --- |
| `linux/settings/src/main.cpp` | 入口与组合根：`--page`（`status`/`t9`/`skin`/`diagnose`/`about`）、`--lang`、`--offline`、`--screenshot <PNG>`；按导航顺序注册五个页面 |
| `linux/settings/src/mainwindow.*` | DTK 原生 `DMainWindow` 外壳（200 px 原生侧栏、`window_chrome::configureTitlebar` 统一标题栏：标题/图标/菜单键（关于/退出，隐藏主题子菜单），仅 DXCB 或 offscreen/minimal 退出嵌入，普通 `xcb` 保持默认嵌入以免叠加 WM 标题栏；见 `docs/verification.md` §13.1）：`DListView` + `QStandardItemModel`/`DStandardItem` 侧栏导航、`QStackedWidget`/`QScrollArea` 页面栈、底部状态栏、页面注册 API、内置托盘生命周期（`start`/`refresh`/`stop`） |
| `linux/settings/src/settings_page.h` | 页面基类接口：`onMessage`/`onEnvironmentChanged`/`setEnvironment`/`refresh`；内嵌 `PageBusyGuard` RAII 单飞忙状态守卫（禁止拷贝/赋值），供同步写入动作串行化，同步写路径不再调用 `processEvents(AllEvents)`（仅 `ExcludeUserInputEvents`） |
| `linux/settings/src/{status_page,t9_settings_page,skin_page,diagnose_page,about_page}.*` | 状态概览、T9 设置、皮肤、诊断与修复、关于页面 |
| `linux/settings/src/settings_store.*` | 读取/合并/写入全部受管 Rime patch 与 `bmzs.txt`，恢复默认 |
| `linux/settings/src/settings_service.*` | 写入后的部署/重载、启动 fcitx、切换 rime 输入法、启动 Onboard、设置默认 Onboard 布局、打开部署安装器、安装随包 Rime Lua 运行库 |
| `linux/settings/src/diagnostics.*` | 离线 21 项 / 在线 23 项只读诊断与 7 个修复动作 |
| `linux/settings/src/skin_page.*`、`skin_store.*`、`skin_theme.*`、`skin_ini.*`、`skin_image.*` | 皮肤页与 fcitx5 classicui 主题管理：预设物化、主题发现、应用/副本/删除/重置/保存编辑、图片组三态、离线预览、`.t9skin` 导入导出、外部变更检测与 `ReloadAddonConfig("classicui")` 重载 |
| `linux/settings/src/onboard_background.*` | 软键盘（Onboard）背景图 `$XDG_CONFIG_HOME/t9linux/onboard-background.png` 的只读状态与缩略图、PNG 校验、原子保存/清除 |
| `linux/settings/src/tray_icon.*` | 控制中心内置托盘：StatusNotifierItem（`org.kde.StatusNotifierItem-<pid>-<n>`，对象 `/StatusNotifierItem`）与 DBusMenu（`/MenuBar`），控制 Onboard 显示/隐藏/切换并打开控制中心 |
| `linux/settings/tests/` | 核心（`tst_settings_core`、`tst_t9_settings_page`、`tst_onboard_background`、`tst_skin_store`、`tst_tray`）与离屏界面（`tst_settings_ui`、`tst_skin_page`、`tst_control_center_e2e`）测试，以及可重放的 `fixtures/control-center-xdg` 夹具 |
| `linux/scripts/t9-onboard` | 软键盘启动包装器（t15）：读取用户级背景图并按 Onboard 窗口圆角区域绘制，无背景时等价于系统 `onboard`；启动前幂等部署用户级 Onboard 布局（`$XDG_DATA_HOME/onboard/layouts/`，原子替换、拒绝符号链接、只写用户目录），检测到 fcitx4 + fcitx-rime 且随包提供运行库时同时部署 `fcitx-rime.so` 与 `librime.so.1` 到 `$XDG_CONFIG_HOME/fcitx/lib` 并重启 fcitx4；参数原样透传，不改变/拦截键盘事件（安装与入口见 `docs/packaging.md`、`docs/tool-mapping.md`） |
| `linux/resources/onboard/xiaobai-t9.onboard`、`xiaobai-t9.svg` | T9 九宫格 + 顶部 `1`–`9` 候选行 Onboard 用户布局唯一资产（380×413、32 键：工具栏 `settings`/`move`/`hide`、候选行、九宫格/方向键区与确认键；由安装器事务安装到用户目录，`t9-onboard` 启动前也会自动部署） |
| `linux/resources/icons/hicolor/scalable/apps/`、`linux/resources/desktop/` | 三套应用图标与桌面入口（`<appid>.installer`、`<appid>.settings`、`<appid>.keyboard`，`<appid>`=`cn.org.huansoft.xiaobai-t9-ime`），经 `cmake --install` 安装到 `share/icons/hicolor/scalable/apps/` 与 `share/applications/`；`keyboard` 入口调用 `t9-onboard` 启动带用户背景的 Onboard 用户布局（`--layout xiaobai-t9 --size 380x413`） |

## 页面与功能

### 状态概览

- 运行环境：系统与内核、输入法框架（fcitx5/fcitx4）及可执行文件/插件、运行状态、用户 Rime 目录、librime 版本/插件/共享数据、Onboard 与用户布局 `xiaobai-t9`、T9 Rime 方案启用状态、版本（Qt/DTK）。离线模式或 `--screenshot` 下不探测运行态。
- 操作按钮（离线模式或框架不受支持时禁用写入/外部命令）：
  - **打开部署安装器**：方案启用、依赖安装与 Onboard 布局写入属于安装器生命周期，状态页只负责移交（`SettingsService::openInstaller`）；
  - **重新部署 Rime**：`rime_deployer --build <用户 Rime 目录> <共享数据目录>`；
  - fcitx4：`fcitx-remote` 退出 0 且 stdout 为 `0`/`1`/`2` 均判运行中（`0`=未激活/关闭，不是未运行；`1`=未激活，`2`=激活），仅非 0 退出码判未运行；退出 0 但空/未知输出给出无法确认原因（UOS 20 原机 172.16.83.128 真实 DDE 拉起与 status0 夹具已复核，`fcitx-remote -r` 重载退出 0，见 `docs/verification.md` §16.1、§16.3；真实桌面键入/切换未实机验收）；
  - **启动 fcitx**：在未运行时启动 `fcitx5`/`fcitx`；
  - **启动屏幕键盘（Onboard）**：`t9-onboard --layout xiaobai-t9 --size 380x413`（`OnboardAdapter` 优先定位项目包装器 `t9-onboard`，找不到时回退到系统 `onboard`；包装器读取用户背景并按原参数启动系统 Onboard，要求 Onboard 与用户布局均已安装）；
  - **切换到 T9（rime）输入法**：`fcitx5-remote -s rime`（fcitx4 为 `fcitx-remote -s rime`），不注入按键；
  - **设为默认 Onboard 布局**：用户级 `gsettings set org.onboard layout xiaobai-t9`（不修改系统级 schema/配置）；
  - **刷新状态**：重新探测环境并推送全部页面。

### T9 设置

T9 设置页管理 `docs/rime-audit.md` §5.7 定义的全部受管键，写入位置全部在用户 Rime 目录（fcitx5 为 `$XDG_DATA_HOME/fcitx5/rime`，fcitx4 为 `$XDG_CONFIG_HOME/fcitx/rime`，以框架与已有配置为准）；受管文件为 `xiaobai_simp.custom.yaml`、`default.custom.yaml` 与 `bmzs.txt`，不触碰共享 schema、`/usr/share/rime-data` 或部署生成的方案文件。

| 界面分组 | 界面项 | 写入键 | 取值与默认 |
| --- | --- | --- | --- |
| 输入与候选 | 选词与改词记忆 | `xiaobai_simp.custom.yaml` → `patch: xiaobai/learning` | 布尔，默认 `true` |
| 输入与候选 | 短语组合 | `patch: xiaobai/combine` | 布尔，默认 `true` |
| 输入与候选 | 编码提示 | `patch: translator/spelling_hints` | `99`（开）/`0`（关），默认开 |
| 输入与候选 | 超四字联想 | `patch: custom_phrase/enable_completion` | 布尔，默认 `false` |
| 输入与候选 | 候选数量 | `default.custom.yaml` → `patch: menu/page_size` | 整数 1–9，默认 `9`（每页候选数） |
| 输入与候选 | 数字编码提示 | `bmzs.txt` | `1`=数字编码，`0`=拼音编码，默认 `0`；`t9_code_comment.lua` 每次调用直接读取，无需重新部署 |
| 表情与联想 | emoji 联想 | `patch: xiaobai/emoji` | 布尔，默认 `true` |
| 表情与联想 | 颜文字联想 | `patch: xiaobai/kaomoji` | 布尔，默认 `false` |
| 7 键与方向键 | 7 键行为 | `patch: speller/delimiter` 与 `patch: speller/algebra` | `分隔（默认）`：`delimiter: "7"`，不插入 xform；`筛选`：`delimiter: ""`，插入 `xform/^;/7/` 与 `xform/;/7/` |
| 7 键与方向键 | 方向键行为 | `patch: key_binder/bindings` | `移动光标（默认）`：Left/Right `send` 为 `Left`/`Right`；`候选翻页`：改为 `Page_Up`/`Page_Down`，仅替换这两条绑定，保留其余绑定 |
| 模糊音与多一码 | 多一码 | `patch: speller/algebra` | 布尔，默认关闭；开启时加入多一码规则 |
| 模糊音与多一码 | 19 组模糊音 | `patch: speller/algebra` | 19 个开关，默认全部关闭；勾选即加入对应规则（规则表固定顺序，与上游 `t9configui` 一致） |
| 应用行为 | 应用后重新部署 Rime / 应用后重载 fcitx | — | 两个开关默认开启；部署/重载失败如实报告，不自动回滚设置文件 |

- 写入前先校验取值并读取现有文件；`SettingsStore` 以整表生成受管键、保留用户其他 patch 键、注释与换行风格，经核心库 `FileTransaction` 备份并原子替换；`SettingsService` 在写入后按开关部署/重载。失败时回显错误与 stderr，不静默成功。
- 页面显示用户方案目录、受管文件/键，并检查必需方案文件（`lua/xiaobai_emoji.lua`、`lua/xiaobai_kaomoji.lua`、`dicts/ywz.dict.yaml`、`lua/xiaobai_learning.lua`、`lua/t9_code_comment.lua`）是否就绪；缺失项提示通过部署安装器补齐后重新部署。
- **恢复默认**：仅从用户补丁中移除受管键（`default.custom.yaml` / `xiaobai_simp.custom.yaml` 只删受管键，`bmzs.txt` 直接移除、读取时按默认 `0`/拼音处理），保留用户其他自定义；不触碰 fcitx5 全局配置与共享 schema。
- **重新读取**：丢弃界面未保存修改，从磁盘重新加载。
- 开关、单选项与数值项使用 DTK 原生控件：每个开关为 `DSwitchButton`（蓝/灰原生开关）配 `DLabel` 标题与可见状态标签（`已开启`/`已关闭`），保留 Space 切换与无障碍勾选状态，并通过 `accessibleDescription()` 暴露同一状态文本；单选使用 `DRadioButton`，候选数量使用 `DSpinBox`，分组面板使用 `DFrame`，标题/正文/禁用色统一使用 `DFontSizeManager` 与 `DPalette` 角色（不使用自绘复选框与硬编码颜色）。
- 离线模式：应用设置、恢复默认与部署/重载禁用；仅允许只读浏览与重新读取。未知框架不显示可写表单并给出原因。

### 皮肤

管理 fcitx5 classicui 的用户级主题与绑定：只写 `$XDG_CONFIG_HOME/fcitx5/conf/classicui.conf` 的 `Theme`/`DarkTheme`/`UseDarkTheme` 三键（键级 INI 修补，保留注释与其他键）与 `$XDG_DATA_HOME/fcitx5/themes/<id>/` 下的 `theme.conf`/PNG；状态、基线、备份与暂存位于 `themes/.xiaobai-t9/`。字体、布局、托盘、DPI 等通用外观键不改写；系统主题与外部用户主题只读，不可原地改写或删除。

- **主题列表**：内置清朗/高对比预设（浅色、深色各一套，未物化前作为预设模板显示）、受管主题（预设物化、副本或导入产生）、系统与用户主题（只读）；条目标注 `内置预设`/`受管`/`系统·只读`/`用户·只读`/`外部修改`/`不可用`，并高亮当前浅色/深色绑定；页头显示 `classicui.conf` 当前绑定、缺失或解析错误提示、写入禁用原因（离线、框架不支持或状态文件损坏）。列表显式使用 `DStyledItemDelegate`（圆角背景、条目间距、`ItemSize` 44 px），高度按主题数在 3–8 行间自适应（替代固定 196 px）。
- **应用主题**：写入绑定并物化预设；勾选“深浅色配对（跟随系统）”时预设按浅/深配对物化并写入 `UseDarkTheme=True`，主题需存在同族另一明暗主题（否则按单个主题固定绑定并提示）；主题已处于当前绑定时提示无需写入。写入后经会话 D-Bus 调用 `ReloadAddonConfig("classicui")`，实测只能确认“已重载/未验证/跳过/失败”中的一种并如实报告，不宣称未确认的生效。
- **创建副本 / 删除 / 重置基线 / 重新读取**：副本生成唯一新 ID 的受管主题（名称加“副本”/“Copy”）；仅受管主题可删除，二次确认（默认按钮为“取消”）后记录事务，被 classicui 使用时改绑同族预设或默认主题；重置基线将被改动的受管键与主题文件恢复到登记基线，保留用户其他配置；“重新读取”丢弃未保存修改并重新发现主题与 `classicui.conf`。
- **编辑主题**（仅受管主题；预设与只读主题须先创建副本）：8 组图片组（输入面板背景、候选高亮、上一页按钮、下一页按钮、菜单背景、菜单高亮、勾选标记、子菜单箭头）逐组选择 `原生`（仅颜色与边框）、`生成 PNG`（按主题配方生成 9-slice PNG）或 `自定义 PNG`（读取用户所选 PNG 并校验），并显示当前模式与实际文件名/状态；`选择 PNG…` 选定自定义图（`DFileDialog`），`重置` 恢复该组默认配方。10 项 fcitx5 classicui 安全颜色键（`InputPanel/NormalColor`、`HighlightColor`、`HighlightBackgroundColor`、`HighlightCandidateColor`、`Background/Color`、`Highlight/Color`；`Menu/NormalColor`、`HighlightCandidateColor`、`Background/Color`、`Highlight/Color`）逐项提供 `DLineEdit` 十六进制输入（`#rrggbb`，支持 `#rrggbbaa`，自动规范化并保持上一有效值）、色块按钮（`DColorDialog`，含 alpha）与单项 `重置`；非法输入不写入草稿、禁用保存并用 `DPalette::TextWarning` 提示，图片组颜色键同时同步其 `fill` 以保证保存/校验一致；`保存编辑` 校验后写入主题目录，可勾选“保存后立即应用”在同事务中把该主题设为当前浅色绑定并重载。未展示的键与未知键保持原样。
- **离线预览**：在内存中按主题颜色、图片组与近似布局绘制候选面板、高亮行、翻页按钮、预编辑 `ni hao` 高亮示例、菜单、10 项色板与状态色预览；不写盘、不重载。离线模式下应用、保存、导入、导出、删除、重置等写入按钮禁用并给出原因。
- **导入 / 导出**：`导入 .t9skin…` 选择自包含目录包或旧主题文件夹（`skin.json` + `theme.conf` + 相对 PNG，校验版本、清单/哈希、禁止符号链接与路径穿越），导入为新受管主题并保留基线；`导出…` 仅导出受管主题或只读用户主题到用户选择的目标目录，生成 `<id>.t9skin/` 目录包，拒绝写入 `$XDG_CONFIG_HOME/fcitx5` 或主题目录之内，且不含状态/备份；文件选择只用于定位源或目标，写入仍由核心库按 XDG 路径完成。
- **外部变更冲突**：受管主题目录内容或 `classicui.conf` 受管键与登记摘要不一致时，在列表/详情与页顶提示；应用、删除、重置、保存、导入等写入前若检测到冲突，弹出二次确认（“覆盖并继续”，默认“取消”），取消时不写任何内容，不静默覆盖；失败时保留原文件并回滚。
- **软键盘背景（Onboard）**：独立于 fcitx5 皮肤，固定保存到 `$XDG_CONFIG_HOME/t9linux/onboard-background.png`；`选择 PNG…` 校验 PNG 后以同目录临时文件原子替换（失败保留旧文件且不残留临时文件），`清除背景` 只删除该文件本身；离线、XDG 配置目录不可用或目标非常规文件时禁用写入；设置/清除后提示需重启经 T9 入口（`t9-onboard`）启动的 Onboard 才生效（该区域不受 fcitx5 框架与皮肤状态文件影响，也不写系统目录）。背景图只由 `t9-onboard` 在 Onboard 自身窗口内绘制，不改 Onboard 系统文件、不注入按键。

### 诊断与修复

- 只读检查分为运行环境、Rime 数据、方案状态、屏幕键盘四组；每项给出级别、详情与可用修复动作；列表显式挂载 `DStyledItemDelegate` 并按级别使用 `DPalette` 颜色角色（`TextLively`/`TextWarning`/`TextTips`）着色，选中项在底部 `DFrame` 详情面板显示完整说明与可用修复；底部显示汇总（错误/警告/提示/正常数量）。离线只读模式（`--offline`、`--screenshot` 或未探测运行态）共 21 项；在线且识别到受支持框架时追加 `input-method`（当前输入法）与 `current-schema`（当前 Rime 方案）两项共 23 项，输入法服务未运行时这两项如实标注“跳过查询”，不执行外部命令。`tst_settings_core` 用夹具环境覆盖了离线 21 项与在线（运行中、未运行）均 23 项及追加项/跳过分支；真实在线查询（fcitx5-remote -n、Rime 插件 D-Bus）仍未在本环境实测。
- 7 个修复动作：`open-installer`（打开部署安装器；安装级问题如共享 Rime 数据缺失/方案未启用提示由安装器处理）、`deploy-rime`（重新部署 Rime）、`reload-fcitx`（重载 fcitx）、`start-fcitx`（启动 fcitx）、`activate-rime`（切换到 rime 输入法）、`start-onboard`（启动屏幕键盘）、`install-rime-runtime`（部署随包 Rime Lua 运行库到用户 fcitx4 目录）；均复用状态页同一套核心库调用。
- 离线模式（`--offline` 或 `--screenshot`）不做运行态探测（当前输入法/当前方案/Onboard 是否运行显示为未探测），修复按钮禁用；仅做只读文件检查。

### 关于

版本与 Qt/DTK 版本、诚实边界、工具重构对照、用户的 Rime 与 Onboard 数据路径。项目官网与上游仓库以短标签 `DCommandLinkButton`（`项目官网`/`上游仓库`）呈现，完整 URL 放在提示与可访问描述中（不直接显示长 URL）；长路径自动换行。所有写入仅发生在用户 XDG 目录。

### 内置托盘（t6）

- 托盘并入 `t9-settings` 进程（`TrayIcon`，QDBusVirtualObject），不新增第三个程序；D-Bus 服务名 `org.kde.StatusNotifierItem-<pid>-<n>`，导出 `/StatusNotifierItem`（`org.kde.StatusNotifierItem`）与 `/MenuBar`（`com.canonical.dbusmenu`）。
- 菜单项：`显示屏幕键盘`、`隐藏屏幕键盘`、`切换屏幕键盘`、分隔符、`打开控制中心`；SNI 左键 `Activate` 切换屏幕键盘、`SecondaryActivate` 打开控制中心、`ContextMenu` 刷新状态/菜单；菜单项根据 Onboard 安装/运行状态启用或禁用。
- 仅通过 `OnboardAdapter`（`isRunning`/`start`/`setVisible`/`toggleVisible`）控制 Onboard；不监听/拦截/合成键盘事件，不弹 `QMessageBox`，动作结果通过状态栏回调反馈；打开控制中心通过可注入回调显示并激活主窗口。
- 降级：无会话 D-Bus（`NoSessionBus`）、对象/服务名注册失败（`Unregistered`）、无 `StatusNotifierWatcher`（`NoWatcher`）或无 `StatusNotifierHost`（`NoHost`）时静默降级，不抛错不阻塞启动，`status()` 仍可读；Watcher 出现/消失与宿主注册变化时自动重试/更新。`start()`/`stop()` 可重复调用，窗口析构时调用 `stop()`。
- 托盘不提供切换其他 Onboard 布局的入口；默认布局设置仍在状态页。

### 可重放 E2E 与夹具

`tst_control_center_e2e`（CTest 项，fixture 位于 `linux/settings/tests/fixtures/control-center-xdg/`）在隔离 `T9_TEST_TMP` 中复制 XDG 夹具，以离屏方式启动**真实构建出的** `t9-settings` 进程，验证：五个页面 `--page status|t9|skin|diagnose|about` 都能启动并生成截图、未知页面返回 2、`--lang zh_CN/en_US` 与 `--help` 输出、离线模式不写文件、不执行外部命令，以及翻译文本落盘。夹具只包含用户 XDG 目录内的样例配置文件（`fcitx5/rime/...`、`fcitx5/profile`、`classicui.conf` 等），可提交仓库、可重复运行，不依赖一次性脚手架。

## 安全与兼容边界

- 不修改 `/usr/share/rime-data/default.yaml` 或 `/usr/share/onboard`、`/usr/share/glib-2.0/schemas` 等系统路径；不调用全局键盘钩子、evdev/uinput、XTest、xdotool 等按键注入/拦截手段。
- 仅使用公开接口：`rime_deployer`/`rime_patch` 读写用户 Rime 目录、`fcitx5-remote`/`fcitx-remote`、`t9-onboard`（参数透传给系统 `onboard --layout`）、用户级 `gsettings`、会话 D-Bus 查询与（托盘）StatusNotifierItem/DBusMenu、`ReloadAddonConfig("classicui")`。本轮审计修复后，主树 Deepin 25（Qt6/DTK6/fcitx5）最终字节构建通过 28/28 CTest、**7220 checks**（C++ 6956 + wrapper 264），UOS 20 原机 172.16.83.128（`.tmp/uos-v20`，Qt5/DTK5/fcitx4）通过 28/28 CTest、**7329 checks**（C++ 7065 + wrapper 264），详见 `docs/verification.md` §17；历史 alpha1-3（7054 / 7215 checks，§16）、alpha1-2 真机 Rime 部署事务验证（T0，§15）与只读检查保留为历史。写 fcitx4 自身 profile 与完整端到端输入仍未实机验收，见 `docs/verification.md` §7、§8、§15–§17。
- 诊断中的 fcitx5-rime 当前方案查询走只读 D-Bus（若可用），不写配置。
- Onboard 的显示/隐藏/切换由内置托盘通过 `OnboardAdapter` 完成；其他布局切换由 Onboard 自身负责。软键盘背景仅由 `t9-onboard` 包装器读取用户背景图并绘制，不修改 Onboard 安装文件、不注入按键。
- 离线模式/`--screenshot` 下不执行外部命令与写操作，便于隔离验证与截图。

## 构建

在项目根目录（仓库约定：只写 `linux/build` 或 `.tmp/` 下的构建目录）：

```bash
# 完整构建并测试（控制中心随默认配置一起构建）
linux/scripts/build.sh --build-dir .tmp/settings-build

# 仅构建控制中心与它的测试
cmake --build .tmp/settings-build --target t9-settings tst_settings_core tst_settings_ui -j4
```

沙箱/宿主工具链不在默认 PATH 时，可通过 `T9_CMAKE`、`T9_CTEST`、`T9_CMAKE_ARGS_FILE` 或项目 `.tmp/toolchain/bin/t9-*` 包装命令构建与运行（见 `linux/scripts/build.sh` 与 `docs/core-library.md`）。控制中心依赖 DTK Widget 与 Qt Widgets；Qt5/DTK5 已在 UOS 20 工作树完成构建与实机验证（见 `docs/verification.md` §7）。

## 运行

```bash
# 正常桌面会话下运行（需要 fcitx5/fcitx 等真实环境）
.tmp/settings-build/settings/t9-settings
.tmp/settings-build/settings/t9-settings --page t9
.tmp/settings-build/settings/t9-settings --offline      # 仅只读检查，不写文件、不执行外部命令
```

`--page` 可选 `status`、`t9`、`skin`、`diagnose`、`about`（默认 `status`）；`--screenshot <PNG>` 隐式启用离线模式，渲染窗口后保存 1000×780 PNG 并退出（需要 `QT_QPA_PLATFORM=offscreen` 或可用显示服务）；非法 `--page`/`--lang` 或缺少截图路径返回 2。

`--lang <auto|zh_CN|en_US>`（默认 `auto`）选择界面语言：优先级为显式非 auto 值 > `T9_LANG` > `LC_ALL`/`LC_MESSAGES`/`LANG` > `zh_CN`（规范化接受 zh/en 常见变体）。翻译文件按 `<catalog>_{zh_CN,en_US}.qm` 仅从 `$T9_I18N_DIR`（必须绝对路径）或 `<appDir>/../share/t9linux/i18n`（安装规则 `share/t9linux/i18n`）加载，经 `XdgPaths::resolveSystemPath` 支持 `T9_SYSROOT`，不搜索当前工作目录或源码树；缺失翻译时回退源语言中文。界面文案由 `t9-update-translations` 从 CMake 源列表提取，四份 `.ts`（`t9-settings`/`t9-installer` × `zh_CN`/`en_US`）经 `t9-lupdate`/`t9-lrelease` 同步后 0 unfinished/0 obsolete/0 vanished/0 空翻译（本轮新增/变更 16 条界面文案双树双语补齐；当前主树 settings 722 / installer 396，UOS 工作树 settings 731 / installer 411，条数以各树 `.ts` 为准；历史 alpha1-3 主树 settings 709 / UOS 721，见 `docs/verification.md` §16.4），`lrelease` 编译为 4 个 `.qm`。第二实例激活失败的 stderr 诊断字符串属命令行/内部诊断，仍为中文 `QStringLiteral`，未做 tr() 国际化，不得描述为全部字符串已国际化。

## 测试

```bash
# 全量（含控制中心、核心库与安装器）
ctest --test-dir .tmp/settings-build --output-on-failure

# 指定控制中心测试（隔离 XDG/假命令；界面测试使用 offscreen Qt 平台）
ctest --test-dir .tmp/settings-build -R 'tst_settings_core|tst_settings_ui|tst_t9_settings_page|tst_skin_store|tst_skin_page|tst_onboard_background|tst_tray|tst_control_center_e2e' --output-on-failure
```

- `tst_settings_core`：设置读取/异常值提示/校验/整表合并写入/保留用户其他键/恢复默认、T9 受管键往返（含 19 组模糊音、7 键分隔/筛选、方向键翻页、多一码、emoji/颜文字、`page_size` 1..9）、诊断项与修复动作、Onboard 布局与启动命令、切换输入法与默认布局命令构造、离线禁用、无框架行为。
- `tst_settings_ui`：五页/外壳渲染与页面注册、导航切换、可用/离线/未知框架场景下按钮启用状态、点击路径（经夹具日志断言实际命令）、写保护、错误提示、`DSwitchButton` 开关与可见“已开启/已关闭”状态标签、`DMainWindow` 侧栏与标题、内置托盘降级/菜单/SNI 行为、截图生成。
- `tst_t9_settings_page`：控件与设置双向映射（`DSwitchButton`/`DRadioButton`/`DSpinBox`）、19 条模糊音逐项/全开全关、`page_size` 边界、分隔符/方向键/多一码、应用与恢复默认（临时 XDG、假 `fcitx5-remote`/`rime_deployer`）、离线禁用、Unknown 框架、应用失败展示错误、bindings 翻页回读回归。
- `tst_skin_store`：classicui 键级补丁、预设/发现/应用/副本/删除/重置/保存编辑、事务与回滚、外部变更、`.t9skin` 导入导出、重载状态。
- `tst_skin_page`：皮肤页离线浏览与内存预览、主题列表 `DStyledItemDelegate` 与自适应高度、10 项颜色键十六进制输入（6/8 位、alpha、非法输入拦截与报错、与图片组 `fill` 同步）、图片组三态与自定义 PNG 校验、应用/副本/删除/重置/保存编辑、导入导出路径拒绝、冲突二次确认与取消不写入、按钮状态、软键盘背景状态/预览/原子替换/清除/离线禁用。
- `tst_onboard_background`：背景路径解析、只读状态与缩略图、PNG 校验、符号链接/超限/目录拒绝、原子替换失败保留旧文件、权限（文件 0600、自建目录 0700）。
- `tst_tray`：SNI/DBusMenu 对象与属性、菜单布局/事件、Onboard 显示/隐藏/切换、Watcher/Host 状态迁移、无总线降级、`stop()` 后注销；使用独立测试夹具，不触碰宿主会话总线。
- `tst_control_center_e2e`（80 checks）：真实 `t9-settings` 进程在隔离 XDG 下验证帮助与未知页退出码 2、五页 `--page` 互异截图（1000×780）、默认页、非法截图路径、离线不写 XDG、zh_CN/en_US 切换、夹具只读回放与第二实例激活/`fcntl` 锁释放检查（离屏偶发 15s 超时稳定性限制见 `docs/verification.md` §17.5）。

测试只写入 `T9_TEST_TMP`（构建目录 `test-tmp/` 下）；系统路径经 `T9_SYSROOT` 映射到只读夹具，不触碰宿主 `/usr/share` 与真实用户配置。测试检查数与全量 CTest 结果以 `docs/verification.md` 的最终记录为准。

## 已知限制与未验证项

- 真实桌面会话中从控制中心点击写入、切换输入法、启动 Onboard、用户级 `gsettings` 持久化默认布局的端到端效果未实机验收；当前证据来自隔离夹具（假命令与临时 XDG）、离屏冒烟与 E2E 夹具。测试中 `gsettings set org.onboard layout xiaobai-t9` 在隔离目录下退出 0，但随后读取未观察到持久化，真实桌面上的 Onboard 是否采用该默认布局需实测确认。UOS 20 原机 172.16.83.128 上已完成 `T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON` 全量构建/CTest（本轮 28/28、7329 checks，见 `docs/verification.md` §17；历史 alpha1-3 7215 checks 见 §16、alpha1-2 7189 checks 见 §15、t17 收尾 7056 checks 见 §13.3）、F-C08 对比度复测（F1 已消除）、F-C13 第二实例激活与 F-C14 桌面入口核验；真实桌面中的完整写操作与 `gsettings` 持久化仍未验收，见 `docs/verification.md` §7、§8、§15–§17。
- 控制中心与安装器的 DTK 原生控件（`DMainWindow`/`DTitlebar`、`DSwitchButton`、`DRadioButton`、`DSpinBox`、`DFrame`、`DStyledItemDelegate`、`DTextEdit`、`DFileDialog` 等）已在 Deepin 25 真桌面截图目检与离屏测试、UOS 20 真桌面核验；深色/高对比主题未系统验收（UOS DTK5.6.16 无 `DGuiApplicationHelper::themeType`，暗色未验）；1.25× 已验证（Deepin 25 与 UOS 20），1.5× 未测。CMake 把 `share/icons`（含 3 个 SVG）复制到 `<build>/share/icons` 与安装前缀，`app_identity` 经主题→SVG 回退可解析，真桌面（主树 Deepin 25 与 UOS 20）均显示应用图标；离屏平台下 DTK 标题栏不绘制应用图标与窗口按钮属 `offscreen` 渲染限制（见 `docs/verification.md` §13.1）；`DComboBox` 下拉箭头使用 DTK 回退绘制。
- 标题栏与双标题栏：`window_platform`/`window_chrome` 统一 DTK5 DXCB 插件加载（仅 `QT_QPA_PLATFORM` 空或主平台 `xcb`）与 `setEmbedMode(false)` 策略（仅 DXCB/offscreen/minimal），设置与安装器共用；`tst_window_platform` 42 checks 覆盖平台矩阵与图标解析；普通 `xcb` 保留嵌入回退（WM 标题栏 + 嵌入的 DTitlebar 菜单行），不会展开为第二条完整标题栏（DSwitchButton 等控件不变）。UOS 20 历史已知问题 F1（DTK5 `DPalette::TextLively` 近白，安装器环境检查页状态/结论行可读性低，`linux/installer/src/installer_window.cpp:128,859`）已由本轮 F-C08 将 7 处状态文字改为 `TextTitle` 消除，真机对比度 5.57–19.77:1（重拍 `f-c08-installer-page0.png`），详见 `docs/verification.md` §13.3、§17.4；诊断列表按级别着色仍使用 `TextLively`/`TextWarning`/`TextTips` 角色，属不同用途。
- 托盘仅在私有 D-Bus 测试夹具中验证 SNI/DBusMenu 协议与状态迁移；真实桌面托盘宿主（StatusNotifierHost/Watcher）接管、图标显示与点击交互未实机验收；无宿主时静默降级。
- fcitx4 与 DTK5/Qt5 已在 UOS 20 复验工作树完成 `T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON` 全量构建（127/127 目标）、本轮 28/28 CTest（真机 7329 checks，见 `docs/verification.md` §17；历史 alpha1-3 7215 checks 见 §16、alpha1-2 7189 checks 见 §15、t17 收尾 7056 checks 见 §13.3）、真实 fcitx4 运行状态/重载复核与 status0 夹具复现、真实桌面界面/标题栏核验及历史真机 Rime 部署事务验证；`fcitx4` 框架下不承诺写 fcitx4 自身 profile（Rime patch 仍写入用户 Rime 目录）。第二实例通过 `XdgPaths::settingsInstanceLockFilePath()` + `fcntl` 锁与 `QLocalServer` 激活已有窗口并退出 0（`--screenshot`/测试排除）；三个桌面入口均带精确 `StartupWMClass`（`t9-installer`/`t9-onboard`/`t9-settings`）。
- 用户 Rime 目录的确定依赖公共核心库 `FcitxController::rimeUserDir()`；未知框架时不显示可写表单。
- 皮肤页基于 fcitx5 classicui 主题模型：不提供 Weasel `weasel.yaml` 键名、自绘候选窗、候选网格/动画、托盘位图自定义；fcitx4 下皮肤写入禁用（Onboard 背景不受影响）。真实桌面中的 fcitx5 `ReloadAddonConfig("classicui")` 重载、主题渲染效果与软键盘背景显示未实机验收，界面证据来自隔离测试与内存预览。
- 软键盘背景仅对经 `t9-onboard` 入口启动的 Onboard 生效；直接运行系统 `onboard` 或其他入口不会读取该背景，界面不负责重启 Onboard。`t9-onboard` 启动前会把已安装资源目录中的 `xiaobai-t9.onboard`/`.svg` 原子部署到当前用户 `$XDG_DATA_HOME/onboard/layouts/`（拒绝符号链接、只写用户目录；资源缺失或失败时告警并回退现有布局），UOS 真桌面已在全新用户目录验证布局加载与工具栏 `move` 拖动。其绘制在 Onboard 自身窗口内进行，依赖系统 Onboard 的 Python 模块（`OnboardGtk`/`LayoutView`）与 `python3-gi`、`cairo`，缺少时向 stderr 输出警告并回退到系统 `onboard`（无自定义背景）；真实桌面 Onboard 弹窗渲染、点击输入与不同 Onboard 版本兼容性未实机验收。
- Onboard 的布局切换、自启动与系统级配置不在控制中心范围内。

统一构建（含控制中心全部测试）与隔离 XDG 下的交付版离屏截图见 `docs/verification.md`。
