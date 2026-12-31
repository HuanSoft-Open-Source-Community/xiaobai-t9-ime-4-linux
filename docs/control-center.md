# 控制中心（t9-settings）

`t9-settings` 是小白 T9 在 Linux 上的日常配置与诊断工具，使用 DTK 原生 Widgets 实现，包含状态概览、T9 设置、快捷短语、皮肤、诊断与修复五个页面，并在同一进程内提供 SNI/DBusMenu 托盘（不额外启动第三程序）；关于信息遵循 DTK 规范，通过标题栏右上角菜单的“关于”打开标准 `DAboutDialog`。

## 界面与导航

- 主窗口为 `DMainWindow`，默认 1000×780，最小 860×600。标题栏经 `window_chrome::configureTitlebar` 统一设置标题、图标、菜单键与“主题”子菜单（浅色/深色/跟随系统，默认跟随系统，通过 DTK `DGuiApplicationHelper::setPaletteType` 为当前应用切换亮暗色）；标题栏菜单的“主题/关于/退出/帮助”文案随应用翻译加载（`TitleBarMenu` 上下文），在 DXCB（Deepin 25 / UOS 20 桌面）或 offscreen/minimal 平台由 DTK 绘制标题栏，普通 `xcb` 保持嵌入模式以避免双标题栏。
- 标题栏左侧侧栏展开按钮经 `window_chrome::configureSidebarToggleButton` 将调色板的 `ButtonText` / `HighlightedText` / `WindowText` 统一为应用亮暗前景色，保留 DTK 勾选交互（收起后可正常再次点击展开），图标颜色只随应用/系统亮暗调色板变化，不因侧栏展开或收起而变色。
- 左侧栏宽 200 px，内部使用带留白的 `DListView`（`QStandardItemModel` + `DStandardItem`）：
  - 每项 42 px 高、圆角 8 px，未选中项不绘制卡片背景（`DStyledItemDelegate::NoNormalState`），仅悬停/选中时显示圆角高亮；
  - 导航图标在运行时按 `QPalette` 前景色/高亮文字色绘制（仪表盘、键盘、水滴、盾牌勾选、信息），亮/暗主题与两套工具链保持一致；
  - 选中项为内缩的蓝色圆角胶囊，文字与图标使用高亮前景色。
- 底部状态栏显示最近一次操作结果；离线/只读模式仅在右侧显示“离线模式”标记。
- 页面标题与主要操作放在同一行右侧（刷新、重新读取、应用等），页面内容尽量使用短标签，内部键名、路径与解释放进工具提示。
- 页面由入口 `main.cpp` 通过 `registerPage(name, title, page)` 注册，外壳不硬编码具体页面。

## 页面

### 状态概览

- 紧凑展示 6 行信息：系统、输入法、Rime、屏幕键盘、T9 方案、版本。路径、内核、插件列表、Onboard 布局 ID 等放在对应值的提示中。
- 环境问题以“发现 N 项环境提醒”显示，完整原因在提示中。
- 常用操作 2×3 按钮：重新部署 Rime、重载 fcitx、切换到 T9 输入法、启动 fcitx、启动屏幕键盘、设为默认布局；标题栏右侧提供“部署安装器”和“刷新”。
- 操作结果以单行“成功：/失败：”显示并通过状态栏同步；离线模式下写操作与外部命令按钮禁用并给出原因提示。

### T9 设置

- 顶部右侧提供“重新读取”“恢复默认”“应用设置”；下方提示区仅显示读取/写入错误、缺失方案文件数量或未识别框架。
- 设置按组排列：输入与候选、表情与联想、按键行为、模糊音与多一码、应用行为。每行左侧为名称，右侧为原生 `DSwitchButton`、`DRadioButton` 或 `DSpinBox`；状态仅在可访问描述与控件绘制中体现，不在每行重复“已开启/已关闭”文字。
- 模糊音（19 组）收进 `DArrowLineDrawer` 抽屉，默认折叠。
- 受管写入与默认值：

| 设置项 | 写入位置 | 取值/默认 |
| --- | --- | --- |
| 选词与改词记忆 | `xiaobai_simp.custom.yaml` → `xiaobai/learning` | 布尔，默认开 |
| 短语组合 | `patch: xiaobai/combine` | 布尔，默认开 |
| 编码提示 | `patch: translator/spelling_hints` | `99`/`0`，默认开 |
| 超四字联想 | `patch: custom_phrase/enable_completion` | 布尔，默认关 |
| 每页候选数 | `default.custom.yaml` → `patch: menu/page_size` | 1–9，默认 9 |
| 数字编码提示 | `bmzs.txt` | `1` 数字编码 / `0` 拼音，默认 `0` |
| emoji 联想 | `patch: xiaobai/emoji` | 布尔，默认开 |
| 颜文字联想 | `patch: xiaobai/kaomoji` | 布尔，默认关 |
| 7 键行为 | `speller/delimiter` 与 `speller/algebra` | 分隔（默认）/筛选 |
| 方向键行为 | `key_binder/bindings` | 移动光标（默认）/候选翻页 |
| 多一码 | `speller/algebra` | 布尔，默认关 |
| 模糊音 19 组 | `speller/algebra` | 默认全部关闭 |

- 写入前校验取值，由 `SettingsStore` 保留用户其他 patch 键、注释与换行，经 `FileTransaction` 备份并原子替换；`SettingsService` 按“应用后重新部署 Rime / 重载 fcitx”开关执行后续动作，失败时保留已保存文件并明确提示“已保存/未生效”。
- “恢复默认”只移除受管键，保留用户其他配置；“重新读取”丢弃未保存修改并从磁盘重载。离线模式禁用写入。

### 快捷短语

- 迁移自早期独立快捷短语面板：固定 9 个槽位（编码 `7661`–`7669`），每行一个短语输入框，留空表示停用该槽位。
- 每个槽位右侧提供带线性 × 图标的清空按钮：仅在该槽位输入框有文字时出现，点击清空对应输入框并保持焦点；按钮以 180ms 展开与淡入出现，清空后同步收缩并淡出隐藏，输入框随按钮宽度变化平滑缩短/恢复避让。
- 词库文件固定为用户 Rime 目录下的 `dicts/xiaobai_quick_phrase.dict.yaml`；读取时解析 `#quick phrase` 标记之后的 `短语<TAB>766<1-9>` 行，保存时保留标记及之前内容并重写 9 个槽位记录，经 `FileTransaction` 原子替换并拒绝符号链接/系统受保护路径。
- 顶部提供“重新读取”“保存并部署”；保存后委托 `SettingsService::applyQuickPhrases` 复用现有 Rime 部署与 fcitx 重载逻辑（fcitx4 仍按停止→部署→启动处理），部署失败时明确提示“已保留但未生效”，不吞错。
- 短语校验：去除首尾空白，拒绝制表符、换行等控制字符与 `#` 开头；词库文件缺失时允许保存并自动创建标准模板，缺少 `#quick phrase` 标记时报错且不覆盖原文件；离线或未识别输入法框架时禁用编辑与保存。
- 方案 `xiaobai_simp.dict.yaml` 通过 `import_tables` 导入该词库；重新部署后即可按编码触发快捷短语。

### 皮肤

- 顶部显示当前绑定（解析为可读主题名）与“重新读取”；主题列表与离线预览左右并排，首屏可见。
- 主题列表行只显示名称、`（内置）` 与当前/不可用标记；来源（预设/受管/系统只读/用户只读）与错误在选中后的单行说明与提示中展示。
- 操作：应用、跟随系统深浅色开关、创建副本、导入、导出、重置、删除。仅受管主题可删除/重置/编辑；预设与只读主题可创建副本后编辑。
- “自定义主题”抽屉默认折叠，包含：
  - 8 组图片组：生成 PNG / 原生 / 自定义 PNG 三态，可选择本地 PNG 或常见图片格式（JPG/JPEG/WebP/BMP/GIF/TIFF，经系统自带 `ffmpeg` 转为 PNG 后校验，结果 ≤2 MiB、≤4096×4096）、重置单个图片组，右侧显示简短状态；
  - 10 项 classicui 颜色：两列布局，每项包含名称、色块、十六进制输入框与重置；支持 `#RRGGBB`/`#RRGGBBAA`，非法输入阻止保存并提示；
  - “保存后立即应用”开关与保存按钮。
- 同时适配两套 fcitx 基线：
  - fcitx5（Deepin 25）：写入 `$XDG_CONFIG_HOME/fcitx5/conf/classicui.conf` 的 `Theme`/`DarkTheme`/`UseDarkTheme` 三键与 `$XDG_DATA_HOME/fcitx5/themes/<id>/{theme.conf,*.png}`，支持浅深配对；重载走 `org.fcitx.Fcitx5` `ReloadAddonConfig("classicui")`。
  - fcitx4（UOS 20 / KOS V10）：写入 `$XDG_CONFIG_HOME/fcitx/conf/fcitx-classic-ui.config` 的 `[ClassicUI] SkinType` 与 `$XDG_CONFIG_HOME/fcitx/skin/<id>/`（同时生成 `theme.conf`、`fcitx_skin.conf` 及 fcitx4 所需配套 PNG，并补齐 Kylin fcitx4 `skin.desc` 必填的 `SkinTrayIcon/Inactive22..128` 各尺寸托盘图标与键，避免旧版 fcitx4 因缺键回退默认皮肤；系统主题另从 `$XDG_DATA_DIRS/fcitx/skin/` 只读发现并自动转换），仅支持单皮肤，浅深配对控件禁用；重载通过会话 D-Bus `org.fcitx.Fcitx` `/inputmethod` 的 `ReloadAddonConfig("ui")` 只重载 UI 插件（不触发 Rime 重载）。
  - 两套基线的状态、基线、暂存分别位于对应主题库根下的 `.xiaobai-t9/`；外部修改冲突在写入前二次确认。
- 支持 `.t9skin` 目录包导入导出（导入为新受管主题，拒绝符号链接/路径穿越；导出拒绝写回 fcitx 配置/主题目录）。
- 软键盘背景：独立于皮肤保存到 `$XDG_CONFIG_HOME/t9linux/onboard-background.png`，提供缩略预览、选择图片（同样支持 PNG 与常见格式经系统 `ffmpeg` 转为 PNG）与清除；仅对经 `t9-onboard` 启动的 Onboard 生效。

### 诊断与修复

- 只读检查：离线 21 项 / 23 项（随框架/运行态探测），覆盖运行环境、Rime 数据、方案状态、屏幕键盘。列表用彩色图标区分为正常/信息/警告/错误，文本为“分组 · 标题”，详细说明在底部详情面板。
- 修复动作共 7 个：打开部署安装器、重新部署 Rime、重载 fcitx、启动 fcitx、切换到 rime 输入法、启动屏幕键盘、部署 Rime Lua 运行库。执行所选修复或批量修复前都会弹出确认对话框；离线模式禁用修复。
- 页头提供“重新检查”“执行修复”“一键修复”：
  - “执行修复”只处理当前选中项；
  - “一键修复”对全部非正常且带修复动作的异常项去重后按安全顺序执行：部署 Lua 运行库 → 部署 Rime → 启动 fcitx → 重载 fcitx → 切换到 rime 输入法 → 启动屏幕键盘 → 打开部署安装器；结果逐项列出成功/失败，并自动重新检查；需要安装器完成的项目仍需在安装器中确认完成。
- 汇总显示“未发现问题 · 共 N 项检查”或“发现 M 个问题 · 共 N 项检查”，详细分类计数在提示中。

### 关于

- 遵循 DTK 设计规范：左侧导航不再提供自定义“关于”页，标题栏右上角菜单提供标准“关于/帮助/退出”项。
- 主入口通过 `window_chrome::configureApplicationAbout` 设置 `DApplication` 产品名称、图标、版本、描述、官网与许可证；点击标题栏“关于”由 DTK 内置 `DAboutDialog` 展示。
- 标题栏菜单 `TitleBarMenu`（含主题子菜单的 `Light Theme`/`Dark Theme`/`System Theme`）与 `DAboutDialog` 上下文文案纳入中英文翻译目录，随 `--lang`/系统语言切换，不再残留英文 About/Exit。

### 内置托盘

- 与主窗口同进程的 StatusNotifierItem（`org.kde.StatusNotifierItem-<pid>-<n>`，对象 `/StatusNotifierItem`）与 DBusMenu（`/MenuBar`）。
- 菜单：显示屏幕键盘、隐藏屏幕键盘、切换屏幕键盘、分隔符、打开控制中心；通过 `OnboardAdapter` 控制 Onboard 显隐/切换，不拦截或合成键盘事件。
- 无会话总线、无 Watcher/Host 时静默降级，不阻塞启动。

## 命令行

```text
t9-settings [--page status|t9|phrase|skin|diagnose] [--lang auto|zh_CN|en_US]
            [--offline] [--screenshot <PNG>]
```

- `--screenshot` 隐式启用离线模式；`--lang` 优先级：显式值 > `T9_LANG` > `LC_ALL`/`LC_MESSAGES`/`LANG` > `zh_CN`。
- 翻译从 `$T9_I18N_DIR`（绝对路径）或 `<appDir>/../share/t9linux/i18n` 加载；缺失时回退中文源文案。CLI 诊断输出统一以 UTF-8 原始字节写入 stderr，不受系统 locale 影响。
- 非截图模式下启用单实例：通过 `fcntl` 锁与 `QLocalServer` 激活已有窗口；第二实例发送激活请求后以退出码 0 退出。

## 写入边界与安全

- 只写用户 XDG 目录；不修改 `/usr/share` 下任何文件。快捷短语词库写入用户 Rime 目录 `dicts/xiaobai_quick_phrase.dict.yaml`，部署安装器升级时保留已有用户词条。
- 不调用全局键盘钩子、evdev/uinput、XTest、xdotool 等输入注入/拦截手段。
- 外部命令仅限 `rime_deployer --build`、`fcitx5-remote`/`fcitx-remote`、`onboard`/`t9-onboard`、用户级 `gsettings` 与会话 D-Bus 公开接口。
- 离线/`--screenshot` 下不执行外部命令、不写入用户目录；随包 PNG 图标确保 DTK5 下也不会因 SVG 图标缓存写入 `XDG_CACHE_HOME`。

## 测试

控制中心测试：`tst_settings_core`、`tst_settings_ui`、`tst_t9_settings_page`、`tst_quick_phrase_page`、`tst_window_chrome`、`tst_skin_store`、`tst_skin_page`、`tst_onboard_background`、`tst_tray`、`tst_control_center_e2e`。覆盖设置读写/校验/恢复、五页渲染与交互、一键修复、紧凑 UI 契约、快捷短语词库事务与部署、皮肤事务与冲突、19 组模糊音、离线禁用、托盘协议与真实进程 CLI/E2E。
