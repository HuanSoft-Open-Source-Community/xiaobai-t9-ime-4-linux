# fcitx5 classicui 皮肤能力审计与 T9 皮肤设置模型设计

> 状态：只读能力审计 + 皮肤模块设计；控制中心皮肤页已按本文模型实现（fcitx5 classicui 用户级主题管理与同页 Onboard 背景图，见 [`docs/control-center.md`](control-center.md)）。真实 fcitx5 重载与渲染效果未实机验收；后续变更须按本文的路径、配置保留、回滚与诚实能力边界落地并独立验收。
>
> 关联：与 [`docs/tool-mapping.md`](tool-mapping.md) 的 §2、§7.3 互引；本文只讨论 fcitx5 classicui 候选外观，不引入自绘候选窗（ceui 不迁移），不移植 Weasel 配色键名，不涉及任何系统键盘事件。

> 临时路径说明：本文审计期间的源码研读副本 `.tmp/skin-audit/` 已在审计结束后清理；下文出现的此类路径为**历史审计记录位置**，仅作复核线索，不表示当前存在；当前证据见 `docs/verification.md` §16 与 `.tmp/fcitx4-fix/`（历史 alpha1-2 证据见 §15 与 `.tmp/t0-uos-rime/`，alpha1-1 证据见 §14 与 `.tmp/package-alpha1/`）。

## 1. 结论速览

- 宿主为 Deepin 25（DDE，X11 会话），`fcitx5 5.1.12-2deepin14`；用户已有 `classicui.conf`（17 个键全部显式设置，含中文注释）与 `deepin-light`/`deepin-dark` 成对主题；用户主题目录尚不存在。
- fcitx5 classicui 的外观控制分两层：`classicui.conf`（布局、字体、托盘、主题选择与跟随系统/强调色/DPI 行为）和 `$XDG_DATA_HOME/fcitx5/themes/<目录名>/theme.conf`（颜色、背景/高亮/按钮/菜单图片、边距、模糊与 X11 阴影定位预留）。**主题目录名是 `Theme`/`DarkTheme` 的选择值，主题元数据 `Name` 只是显示名。**
- classicui **没有**圆角半径、投影、通用透明度、候选格点/换行、候选间距、独立预编辑样式等原生键。候选高亮/背景的圆角与阴影只能通过 PNG + 9-slice 边距实现；`EnableBlur` 只在 KWin 合成器（X11 或 Wayland 的 KDE blur 协议）有效，DDE 上不能当作可用能力承诺；`ShadowMargin` 只参与 XCB 窗口定位预留，不绘制阴影。
- 重载路径必须精确：直接改文件后调用会话总线 `org.fcitx.Fcitx5` 的 `/controller` 接口 `org.fcitx.Fcitx.Controller1.ReloadAddonConfig("classicui")`；`fcitx5-remote -r` 走的是 `ReloadConfig`，只重读全局 `config`，**不会重载 classicui.conf 或主题**。`SetConfig` 会整文件重写 `classicui.conf`（丢注释），`SetSubConfig("theme/<name>")` 未校验 `name` 路径穿越；本工具都不使用。
- 上游 `t9skin` 只是对固定 `weasel.yaml` 做行号/字符串替换的 WinForms 单主题配色器（实核为 **13 个颜色槽 + 3 个阴影项**，`docs/tool-mapping.md` 旧文写的“14 个颜色槽”应按源码更正），无多主题、导入导出、重置、回滚、预览或 i18n；`t9configui` 不管理皮肤，其初始化还会把 `weasel.custom.yaml` 重写为 `dota_2`，不可复用。
- 目标模型以**原生文件为唯一真值**：预设/自定义只生成真实的 `theme.conf` + PNG 资源并写入用户目录；隐藏 `.xiaobai-t9/` 仅保存所有权、生成配方、基线、备份与事务状态，删掉它主题仍可被 fcitx5 直接使用。内置两套浅/深预设（清朗、高对比），其中“清朗”用应用侧生成 9-slice PNG 实现圆角与柔和阴影，“高对比”全程使用原生颜色/边框键，完整示范“生成资源”和“原生键”两种模式；字体、候选方向、托盘、DPI 等通用偏好与皮肤预设分离，应用预设不覆盖它们。
- 模型包含：逐项自定义（全部原生键可达）、图片组三态（生成/原生/自定义 PNG）、复制/删除/恢复基线/事务回滚、用户主题目录包导入/导出、离线实时预览与可回滚的桌面真实预览、`zh_CN`/`en` 的主题元数据与集中式界面文案范围，以及只写 `$XDG_DATA_HOME/fcitx5/themes` 与 `$XDG_CONFIG_HOME/fcitx5/conf/classicui.conf` 的路径与既有配置保留规则。

## 2. 宿主与证据

所有审计均为只读：未修改 `/run/host/rootfs`、`/usr/share`、用户 `~/.config`/`~/.local`，未向 fcitx5 发送配置写入或重载请求，未进行 git 写操作。源码研读副本在 `.tmp/skin-audit/`（已忽略）。

| 项目 | 实测值/位置 | 依据 |
| --- | --- | --- |
| 宿主版本 | Deepin 25 (`crimson`)，`XDG_CURRENT_DESKTOP=DDE`，`XDG_SESSION_TYPE=x11` | `/run/host/rootfs/etc/os-release`；环境变量 |
| fcitx5 组件 | `fcitx5`/`fcitx5-modules`/`fcitx5-data` `5.1.12-2deepin14`；`fcitx5-theme-deepin 1.0.1-1`；`deepin-fcitx5configtool-plugin 6.0.42`；`fcitx5-rime 5.1.10-2deepin1` | `dpkg-query --admindir=/run/host/rootfs/var/lib/dpkg` |
| classicui 实现 | `/run/host/rootfs/usr/lib/x86_64-linux-gnu/fcitx5/libclassicui.so`（944,912 字节）；addon 元数据 `/run/host/rootfs/usr/share/fcitx5/addon/classicui.conf`（`Category=UI`、`Configurable=True`、`OnDemand=True`） | 文件与 `strings` 只读核对 |
| 上游源码 | fcitx5 tag `5.1.12`：`src/ui/classic/{theme.h,theme.cpp,classicui.h,classicui.cpp,inputwindow.cpp,xcbinputwindow.cpp,xcbtraywindow.cpp,xcbmenu.cpp,waylandinputwindow.cpp,xcbui.cpp,classicui.conf.in.in,classicui_public.h}`，及 `standardpath.cpp`、`iniparser.cpp`、`configuration.cpp`、`color.cpp`、`instance.cpp`、`dbusmodule.cpp`、`remote.cpp` | GitHub raw 拉取到 `.tmp/skin-audit/fcitx5/`（逐文件行号引用见正文） |
| 系统主题 | `/run/host/rootfs/usr/share/fcitx5/themes/{default,default-dark,deepin-light,deepin-dark}`，资源为 `panel.png`/`prev.png`/`next.png`/`arrow.png`/`radio.png` | 目录与 `theme.conf` 实读 |
| 用户主题 | `~/.local/share/fcitx5/themes` **不存在**（无历史用户主题） | 文件系统只读检查 |
| 用户 classicui.conf | `~/.config/fcitx5/conf/classicui.conf`（35 行，17 键全部显式，含中文注释）：`Vertical Candidate List=False`、`WheelForPaging=True`、`Font="Sans 10"`、`MenuFont="Sans 10"`、`TrayFont="Sans Bold 10"`、`TrayOutlineColor=#000000`、`TrayTextColor=#ffffff`、`PreferTextIcon=False`、`ShowLayoutNameInIcon=True`、`UseInputMethodLanguageToDisplayText=True`、`Theme=deepin-light`、`DarkTheme=deepin-dark`、`UseDarkTheme=True`、`UseAccentColor=False`、`PerScreenDPI=False`、`ForceWaylandDPI=0`、`EnableFractionalScale=False` | 只读实读；`~/.config/fcitx5` 另有 `profile`、`config` 等，均不在本模块写入范围 |
| 路径环境 | `XDG_CONFIG_HOME=/home/yxzl/.config`、`XDG_DATA_HOME=/home/yxzl/.local/share`，`FCITX_CONFIG_HOME`/`FCITX_DATA_HOME` 未设置 | 环境变量 |

**证据限制**：Deepin 对 `libclassicui.so` 的补丁未做反编译，只通过宿主二进制字符串、addon/主题文件与上游 tag `5.1.12` 源码交叉核对；未核实的差异不写入“保证生效”的界面能力。宿主 `default` 主题包含 `ScaleWithDPI=True`（第 18 行），但上游 5.1.12 `ThemeConfig` 无此键、宿主库字符串也没有 `ScaleWithDPI`，按未知键忽略，不纳入可配置项。重载/主题加载行为来自源码核对，重载方法与 D-Bus 路径名称参考既有只读内省记录（`docs/tool-mapping.md` §8.2）；本任务未向宿主 fcitx5 发起写/重载调用。

## 3. `classicui.conf` 可配置能力（17 键）

类型、默认值与标签取自 `.tmp/skin-audit/fcitx5/classicui.h:117-200`；行为依据 `inputwindow.cpp`、`theme.cpp`、`xcbinputwindow.cpp`、`waylandinputwindow.cpp`、`classicui.cpp`。

| 键名 | 类型 / 默认值 | 实际作用与受限说明 | 目标模型归属 |
| --- | --- | --- | --- |
| `Vertical Candidate List` | bool / `False` | 候选竖排/横排。应用通过 `CandidateLayoutHint::Vertical/Horizontal` 可强制覆盖（`inputwindow.cpp:444-448,553-557`）；`FullWidthHighlight` 只影响竖排高亮。 | 通用外观（不随皮肤预设改写） |
| `WheelForPaging` | bool / `True` | 鼠标滚轮翻页。 | 通用外观 |
| `Font` | string / `"Sans 10"`（Pango 描述） | 输入窗上/下栏、预编辑、候选与内嵌翻页标签的统一字体；Pango 解析失败时回退系统字体。主题不能携带字体。 | 通用外观（独立卡片） |
| `MenuFont` | string / `"Sans 10"` | 仅 X11 `xembed` 托盘的 classicui 自绘菜单有效（`xcbmenu.cpp:400+`）；其他菜单无效。 | 通用外观·高级（写明限制） |
| `TrayFont` | string / `"Sans Bold 10"` | 仅文字托盘图标生效（`theme.cpp:374-417`：字体族取自该串，实际字号被替换为 `size*0.7` 并随文本宽度缩放）；图像图标不受影响。 | 通用外观·高级 |
| `TrayOutlineColor` | Color / `#000000` | 文字托盘图标描边；alpha>0 时描边宽度 `min(4,(pixelSize+4)/8)`。 | 通用外观·托盘 |
| `TrayTextColor` | Color / `#ffffff` | 文字托盘图标前景色。 | 通用外观·托盘 |
| `PreferTextIcon` | bool / `False` | 强制优先文字图标；开启时 `ShowLayoutNameInIcon` 被忽略。 | 通用外观·托盘 |
| `ShowLayoutNameInIcon` | bool / `True` | 组内存在多个活动布局时在文字图标显示布局名；无多布局时无效果。 | 通用外观·托盘 |
| `UseInputMethodLanguageToDisplayText` | bool / `True` | 用输入法语言标记选择本地化字形（依赖字体覆盖，不保证每个字形都存在）。 | 通用外观·托盘 |
| `Theme` | string（非空）/ `"default"` | 主题**目录名**；显示名取该主题 `Metadata/Name` 的本地化结果。可选项来自经典配置工具枚举（用户+系统 `themes` 下含有效 `theme.conf` 且 `Name` 非空的目录）。找不到时 `Theme::load` 静默退回内置默认外观。 | 主题绑定（受管键） |
| `DarkTheme` | string / `"default-dark"` | `UseDarkTheme=True` 且系统为深色时使用的主题目录名；语义同 `Theme`。 | 主题绑定（受管键） |
| `UseDarkTheme` | bool / `False` | 是否跟随桌面深浅色（经 xdg-desktop-portal `org.freedesktop.appearance color-scheme`；无 portal 时不保证随系统变化）。关闭时只使用 `Theme`。 | 主题绑定（受管键） |
| `UseAccentColor` | bool / `True` | 桌面 portal 提供 `accent-color` **且**主题的 `[AccentColorField]` 声明了可替换字段时才生效；`deepin-light/dark` 未声明，用户当前为 `False`。 | 通用外观·高级（写明三方条件） |
| `PerScreenDPI` | bool / `False` | X11 按屏幕 DPI；XWayland 下恒禁用。 | 通用外观·高级 |
| `ForceWaylandDPI` | int ≥0 / `0` | `0` 关闭；非 0 强制覆盖 Wayland 字体 DPI。 | 通用外观·高级 |
| `EnableFractionalScale` | bool / `True` | 分数缩放，需合成器支持；不支持时无效。 | 通用外观·高级 |

**配置语义**

- 配置读取按 fcitx `StandardPath`：用户主目录取 `ConfigHome = defaultPath("XDG_CONFIG_HOME", ".config")`，若 `FCITX_CONFIG_HOME` 非空则覆盖主目录，配置路径为 `<用户配置目录>/fcitx5/conf/classicui.conf`；数据目录同理 `XDG_DATA_HOME/.local/share` 与 `FCITX_DATA_HOME`（`standardpath.cpp:90-137,197-236`）。环境变量为空/未设才用默认；非空即按原值使用（相对路径也不被忽略，与 XDG 规范的“忽略相对路径”不同）。
- `ClassicUI::setConfig`（`classicui.h`）会 `config_.load(config, true)` → `safeSaveAsIni(config_, "conf/classicui.conf")` → `reloadTheme()`；`save` 会按完整配置模型重写文件，**不保留原注释/未知键/顺序**。
- `reloadConfig()` 用 `readAsIni(config_, "conf/classicui.conf")` 重新加载，配置模型没有的键被忽略、缺失键回默认（`iniparser.cpp:156-163`；`configuration.cpp:105-120`）；非法值会让对应 option 重置为默认而不是继承旧值。

## 4. `theme.conf` 可配置能力

### 4.1 值类型

| 类型 | 格式与默认 | 说明 |
| --- | --- | --- |
| Color | `#RRGGBB` 或 `#RRGGBBAA`（alpha 缺省 `FF`）；非法值解析失败 | 只接受 6/8 位十六进制（`color.cpp:67-108`）；UI 规范输出 `#rrggbbaa`，允许省略 `FF`。 |
| bool | `True` / `False` | 解析大小写不敏感；统一写 `True`/`False`。 |
| int | 十进制整数 | 边距等要求 ≥0（`IntConstraint`）；没有主题级上限，由应用做输入上限。 |
| string | 引号转义按 fcitx INI 规则 | 空值写 `Key=`；含空格/引号时按 fcitx 写出规则加引号（如枚举 `"Last Candidate"`/`"Top Left"`）。 |
| 枚举 | 规范英文 token | `PageButtonAlignment`: `Top`/`First Candidate`/`Center`/`Last Candidate`/`Bottom`（默认 `Bottom`）；`Gravity`: 九向 `Top Left`…`Bottom Right`（默认 `Top Left`）。**不能写本地化值。** |
| I18NString | `Key`（默认/英文）+ `Key[zh_CN]` 等 | 用于 `Metadata/Name` 与 `Description`；fcitx 按界面 locale 选择，缺失回退默认。 |
| MarginConfig | `Left`/`Right`/`Top`/`Bottom` 四个 int，默认 0 | 分别定义，不是单值。 |
| 图片路径 | 主题目录内相对文件名，空=无图 | fcitx 以 `themes/<主题目录名>/<Image>` 打开；不支持子目录约定，不应写绝对路径/`..`。 |

### 4.2 选项全集与默认值

**InputPanel**（`ThemeConfig` 的 `[InputPanel]`）

| 键名 | 类型 / 默认值 | 实际作用与限制 |
| --- | --- | --- |
| `NormalColor` | Color / `#000000ff` | 输入窗普通文字（预编辑、未高亮候选、上下栏）。 |
| `HighlightColor` | Color / `#ffffffff` | 输入窗 `TextFormatFlag::HighLight` 文字（预编辑/高亮标签片段，`inputwindow.cpp` 中 `inputPanelHighlightText`）。 |
| `HighlightBackgroundColor` | Color / `#a5a5a5ff` | 上述 `HighLight` 文字的背景；alpha 为 0 时不画背景，`inputPanelHighlight()` 被高亮逻辑查询。 |
| `HighlightCandidateColor` | Color / `#ffffffff` | 当前选中候选的文字色（`highlightCandidate` 格式）。 |
| `EnableBlur` | bool / `False` | 仅 KWin：X11 设置 `_KDE_NET_WM_BLUR_BEHIND_REGION`（`xcbinputwindow.cpp:193-198`），Wayland 用 `org_kde_kwin_blur_manager`（`waylandinputwindow.cpp:124-138`）；其他桌面无效。 |
| `BlurMask` | string / 空 | 模糊区域用的图片名；空则用窗口/模糊边距矩形（`Theme::load` 把 `maskConfig_.image` 设为它）。 |
| `BlurMargin` | MarginConfig / 0×4 | 模糊区域边缘收缩；仅模糊场景。 |
| `FullWidthHighlight` | bool / `True` | 仅在竖排时把选中候选高亮宽度扩展到扣除内容/文本边距后的全宽（`inputwindow.cpp:553+`）。 |
| `PageButtonAlignment` | enum / `Bottom` | 内嵌翻页按钮垂直对齐方式（Top/First Candidate/Center/Last Candidate/Bottom）。 |
| `Background` | BackgroundImageConfig / 全默认 | 输入窗体背景（见 4.3）；`Image` 有效时 `Color`/`BorderColor`/`BorderWidth` 被忽略。 |
| `Highlight` | HighlightBackgroundImageConfig / 全默认 | 候选高亮矩形背景（见 4.3）；`Margin` 同时用于 9-slice 边距和候选文字四周扩展。 |
| `ContentMargin` | MarginConfig / 0×4 | 内容区相对窗口的外边距；决定窗口最小尺寸（`sizeHint` 加总 L+R/T+B）。 |
| `TextMargin` | MarginConfig / 0×4 | 每个文本/候选单元的左右上下内边距；同时决定候选之间和上下栏间距（没有独立 candidate spacing）。 |
| `PrevPage` / `NextPage` | ActionImageConfig / `Image` 空、`ClickMargin` 0×4 | 内嵌翻页按钮。仅当有候选且 `(hasPrev \|\| hasNext)` 且**两张图的 Image 都有效**才显示；纯色/无图不会生成按钮。 |
| `ShadowMargin` | MarginConfig / 0×4 | 仅 X11 屏幕边缘定位时从可用宽高扣除（`xcbinputwindow.cpp:75-120`），**不绘制阴影**；Wayland 不使用。 |

**Menu**（`[Menu]`）

| 键名 | 类型 / 默认值 | 实际作用与限制 |
| --- | --- | --- |
| `NormalColor` | Color / `#000000ff` | classicui 自绘菜单普通项文字。 |
| `HighlightCandidateColor` | Color / `#ffffffff` | 菜单选中项文字（源码配置键名为 `HighlightCandidateColor`，tooltip 写 “Selected Item text color”）。 |
| `Spacing` | int / `0` | 相邻非分隔条菜单项之间的额外垂直间距（`xcbmenu.cpp:400+`）。 |
| `Background` | BackgroundImageConfig / 全默认 | 菜单背景。 |
| `Highlight` | BackgroundImageConfig / 全默认 | 菜单选中项高亮背景；`Margin` 同时用于 9-slice 与选中区域扩展。 |
| `Separator` | BackgroundImageConfig / 全默认 | 分隔条；有图时按图片尺寸语义绘制（高度路径为 2），纯色/合成矩形按主题绘制的 20px 最小高度相关行为需实测验证。 |
| `CheckBox` | BackgroundImageConfig / 全默认 | 勾选项图标；仅 `isChecked_` 时绘制（无图且无色时不可见）。 |
| `SubMenu` | BackgroundImageConfig / 全默认 | 有子菜单时绘制的箭头/标识。 |
| `ContentMargin` | MarginConfig / 0×4 | 菜单内容外边距。 |
| `TextMargin` | MarginConfig / 0×4 | 菜单项文字内边距；菜单项尺寸与定位依赖它。 |

**Metadata 与 AccentColorField**（`[Metadata]`、`[AccentColorField]`）

| 键名 | 类型 / 默认值 | 说明 |
| --- | --- | --- |
| `Name` | I18NString / 默认无 | 显示名；必须非空才会出现在 `getConfig()` 主题枚举里。目录名与显示名分离。 |
| `Version` | int / `1` | 元数据版本；不参与兼容性判断。 |
| `Author` | string / 空 | 作者，不本地化。 |
| `Description` | I18NString / 空 | 描述，可本地化。 |
| `AccentColorField` | `[AccentColorField]` 节下以序号子键 `0=…`、`1=…` 赋值 / 空 | 可被桌面强调色替换的字段枚举，共 10 个：`Input Panel Border`、`Input Panel Highlight Candidate Background`、`Input Panel Highlight Candidate Border`、`Input Panel Highlight`、`Input Panel Background`、`Menu Background`、`Menu Border`、`Menu Selected Item Background`、`Menu Selected Item Border`、`Menu Separator`（名称与 `theme.h` 的 `ColorField` 枚举一致；宿主 `default`/`default-dark` 均以 `0`–`5` 列出其中 6 个）。 |

**嵌套 BackgroundImageConfig（`Background`/`Highlight`/`Separator`/`CheckBox`/`SubMenu` 共用）**

| 子键 | 类型 / 默认值 | 说明 |
| --- | --- | --- |
| `Image` | string / 空 | 背景图片文件名，路径 `themes/<name>/<Image>`；图片存在且有效时优先于纯色生成参数。 |
| `Color` | Color / `#ffffff` | 无 `Image` 时用该色生成矩形；alpha 控制背景透明度。 |
| `BorderColor` | Color / `#ffffff00` | 无 `Image` 时的边框色（透明则无边框）。 |
| `BorderWidth` | int ≥0 / `0` | 无 `Image` 时的边框宽；源码会把实际宽度夹到 `min(四边 Margin)`，因此通常需 `Margin ≥ BorderWidth` 才能看到边框。 |
| `Overlay` | string / 空 | 叠加在背景之上的图片文件名；加载失败按无 overlay 处理。 |
| `Gravity` | enum / `Top Left` | overlay 的九向对齐基准。 |
| `OverlayOffsetX` / `OverlayOffsetY` | int / `0` | overlay 偏移。 |
| `HideOverlayIfOversize` | bool / `False` | overlay 超出裁剪区时隐藏（而不是按裁剪区裁剪）。 |
| `Margin` | MarginConfig / 0×4 | 9-slice 边距；小图小于边距之和时源码按 1px 拉伸区处理。 |
| `OverlayClipMargin` | MarginConfig / 0×4 | overlay 裁剪区边距。 |
| `HighlightClickMargin` | MarginConfig / 0×4 | 仅 `[InputPanel] Highlight`（HighlightBackgroundImageConfig）额外有；`[Menu] Highlight` 没有此键。控制高亮命中区域收缩，不改变绘制尺寸。 |

**ActionImageConfig（`PrevPage`/`NextPage`）**：`Image`（string，空=不显示）、`ClickMargin`（MarginConfig，0×4；命中区域收缩，不改变图像绘制）。

### 4.3 渲染、布局与交互语义（决定模型能诚实承诺什么）

- **图片来源**（`theme.cpp:203-235,295-373`）：`.png` 用 Cairo PNG 读取；其他由 GdkPixbuf 支持（SVG/SVGZ/BMP/XPM 等取决于宿主 loader）。为保证可验证与安全，**本工具受管主题只接受 PNG**；系统主题里的非 PNG 只读展示，“复制为自定义”遇到非 PNG 或缺失资源时明确报错中止，不静默降级。
- **纯色合成矩形**：无 `Image` 时，`BackgroundImageConfig` 生成最小边 20px 的合成图：`width=L+R+max(L+R,20)`，高度同理；`BorderWidth` 先夹到 `min(四边 Margin)`，再先画 `BorderColor` 全幅、裁剪内矩形画 `Color`。因此纯色背景若有边框，应有足够 `Margin`。
- **9-slice**（`theme.cpp:488-630`）：四角保形、四边单轴拉伸、中心双轴拉伸；`Margin` 是切图线。生成圆角/描边/投影时，边距必须覆盖圆角+描边+投影外扩，否则拉伸切到圆角会变形。
- **overlay**：先画背景图，再按 `Gravity`+偏移定位 overlay 并用 `OverlayClipMargin` 得裁剪矩形；右/下对齐方向的偏移以相反方向扣除（`theme.cpp:691-712`）；`HideOverlayIfOversize` 为真且 overlay 不完全在裁剪矩形内则不画，否则只画交集（`theme.cpp:632-734`）。
- **输入窗尺寸**（`inputwindow.cpp:395-493`）：`width = max(上栏文本宽+textMargin(L+R), 下栏…, 横排候选总宽+各自 textMargin) + contentMargin(L+R)`；`height = 行高总和 + textMargin 上下 + contentMargin 上下`；竖排按候选累加。候选中每项左右加 `textMargin.left+right`。若显示翻页按钮且两图均 valid，宽度再加 `prev.width()+next.width()`。**`Background.Margin` 不参与尺寸计算，只是 9-slice 切图边距；窗口内边距由 `ContentMargin`/`TextMargin` 决定。**
- **输入窗绘制**（`inputwindow.cpp:496-734`）：`paint()` 先 `cairo_scale(scale)` 再按 1.0 alpha 画背景；文字先按 `textMargin`，行/上下栏用 `fontHeight+textMargin`；预编辑光标画 2px 竖线；候选高亮矩形位置 `(x-highlightMargin.left, y-highlightMargin.top)`，尺寸 `(highlightWidth+marginL+R, vheight+marginT+B)`；`FullWidthHighlight && vertical` 时 `highlightWidth = width - contentMargin(L+R) - textMargin(L+R)`。翻页按钮显示条件严格依赖 `prev.valid() && next.valid()`；禁用 alpha=0.3、悬停 0.7、正常 1.0；点击区再按各自 `ClickMargin` 收缩。
- **布局方向**：只存在横排单行/竖排单列，无网格/多列/换行；候选间距没有独立键。应用可强制 `layoutHint` 覆盖 `Vertical Candidate List`。
- **预编辑**：无独立颜色集；普通/高亮文字共用 `NormalColor`/`HighlightColor`/`HighlightBackgroundColor` 与 `Font`；内联/窗口预编辑策略由 fcitx5-rime 等输入法引擎决定，不属于主题。
- **菜单**（`xcbmenu.cpp:400-588`）：使用 `MenuFont` 与 `[Menu]`；`Spacing` 在每个非分隔项前累加（首项前不加）；`CheckBox` 仅勾选时按图像/颜色绘制；`SubMenu` 有子项时画；高亮背景先于图标与文字；分隔条不画文字。只有 X11 `xembed` 托盘弹出菜单走该路径。
- **托盘**（`xcbtraywindow.cpp:354-393`，`theme.cpp:268-293,374-417`）：X11 XCB 托盘用 `theme.loadImage(icon,label,size,parent)`：label 非空且（`PreferTextIcon=True` 或 icon 为 `input-keyboard` 且当前组有两个键盘布局）时走文字图标，否则按当前图标主题找图，找不到/加载失败再回退文字图标；文字用 `TrayFont` 的字体族 + 计算像素大小 + `TrayTextColor`/`TrayOutlineColor`。Wayland 无 XCB 托盘主题绘制，SNI 图标由 `labelIcon` 生成。**主题目录不能自定义托盘位图**。
- **强调色**：`Theme::populateColor(accent)` 只处理 `AccentColorField` 声明的字段，并派生对应文字前景；没有声明字段的主题即使 `UseAccentColor=True` 也完全不变（`deepin-light/dark` 即如此）。
- **DPI**：字体尺寸由 Pango 字号与 `PerScreenDPI`/`ForceWaylandDPI` 等决定；主题没有 DPI/缩放键，也没有高 DPI 多倍图目录约定。

### 4.4 受限能力与不可伪造项

| 外观诉求 | 原生支持 | 结论/替代实现 |
| --- | --- | --- |
| 圆角面板/候选高亮/菜单 | 无 radius 键 | PNG 9-slice；内置预设由应用生成 PNG 并写 `Image`+`Margin`；**不是原生键**，卸载工具后 PNG 仍有效。 |
| 阴影 | 无投影键 | 烘焙进 PNG（透明投影区与 `Margin` 一体）；`ShadowMargin` 只做 X11 贴边防遮挡预留，不绘制投影。 |
| 任意整体透明度 | 无 opacity 键 | 通过颜色 alpha（纯色背景/高亮）或 PNG alpha 实现；文字、菜单、托盘分别控制。 |
| 毛玻璃模糊 | `EnableBlur`/`BlurMask`/`BlurMargin`，仅 KWin | 不作为通用能力或预设卖点；UI 高级区标注“仅 KWin 合成器，DDE 不保证”，离线预览不模拟。 |
| 候选间距 | 无 | `TextMargin`（同时影响文本块留白）与 `Menu/Spacing`；说明其连带效果，不伪造独立数值。 |
| 候选网格/换行/多列 | 无 | 仅横排/竖排。 |
| 每候选独立字体/字号 | 无 | 统一 `Font`/`MenuFont`/`TrayFont`；Tray 字号特殊。 |
| 预编辑单独配色 | 无 | 共享 InputPanel 颜色。 |
| 动画/过渡 | 无 | 不提供。 |
| 自定义托盘位图 | 无（主题层） | 走图标主题或文字图标；不提供虚假入口。 |
| 强调色 | 有条件 | 主题声明 `AccentColorField` + portal 提供 + `UseAccentColor=True`，三者同时满足才生效。 |
| 跟随系统深浅色 | 有条件 | 依赖 portal `color-scheme`；手动“固定/不跟随”始终可用。 |

## 5. 加载、覆盖与重载机制

### 5.1 主题发现与加载

- `ClassicUI::getConfig()`（`classicui.cpp:265-311`）在 `StandardPath::PkgData` 的 `themes`（用户+系统目录扫描）收集直接子目录，目录下 `theme.conf` 可读且 `Metadata/Name` 默认值非空才列为候选；显示名用 locale 匹配；另有 Plasma 特殊项（`plasma`，实验性）。`themes` 下隐藏目录（如 `.xiaobai-t9`）没有根 `theme.conf` 会被跳过。
- `Theme::load(name)`（`theme.cpp:756-791`）顺序：重置并载入 `ThemeConfig` 默认值 → 若有**系统** `themes/<name>/theme.conf` 则 partial 覆盖 → 再若有**用户**同名文件则 partial 覆盖；最终 `populateColor(accent)`。因此：
  - 用户主题与系统主题**同名目录**时按键合并，缺失键从系统主题继承，不是整文件替换；
  - 文件值非法时该 option 回默认，而不是继承上一层主题（`configuration.cpp:105-120`）；主题目录不存在时静默回默认外观；
  - `Theme`/`DarkTheme` 的值必须是目录名，`Name[zh_CN]` 只影响显示。
- 图片从 `themes/<name>/<Image>` 经 `StandardPath::open(PkgData, ...)` 读取，用户同名资源优先。

> **模型含义**：受管主题始终写**完整规范化的 `theme.conf`**（列出全部已知键，即使为默认值），避免同名系统主题将来出现时从系统主题“漏入”未写键；也是把导入/稀疏主题变成自包含主题的前提。

### 5.2 重载与刷新

| 方式 | 实际效果 | 本工具是否使用 |
| --- | --- | --- |
| 直接原子写 `classicui.conf` / `theme.conf` 后调用会话总线 `org.fcitx.Fcitx5` → `/controller` → `org.fcitx.Fcitx.Controller1.ReloadAddonConfig("classicui")` | `Instance::reloadAddonConfig("classicui")` → `ClassicUI::reloadConfig()`：`readAsIni(config_, "conf/classicui.conf")` + `reloadTheme()`，重新读盘加载当前选中主题（`dbusmodule.cpp:158-160,728`；`instance.cpp:1973-1979`；`classicui.cpp:152-155`）。 | **唯一使用的重载方式**。 |
| `fcitx5-remote -r` | 映射 `FCITX_DBUS_RELOAD_CONFIG` → `Controller1.ReloadConfig` → `Instance::reloadConfig()` 只重读全局 `config`（`remote.cpp:105-107`；`instance.cpp:1987+`）；**不重载 classicui 配置/主题**。 | 否；文档必须提醒不能靠它刷新皮肤。 |
| `Controller1.SetConfig("fcitx://config/addon/classicui", raw)` | `ClassicUI::setConfig`：partial load → `safeSaveAsIni` 整文件重写 → `reloadTheme()`；会丢注释/未知键/顺序。 | 否（违反保留既有配置）。 |
| `Controller1.SetSubConfig("theme/<name>", raw)` / `GetSubConfig` | `name` 只检查非空、不校验 `/` 或 `..`，直接拼 `themes/<name>/theme.conf`；存在路径穿越风险，且语义是半成品草稿。 | 否；本工具自行校验目录名与完整文件。 |
| 环境变化自动刷新 | `reloadTheme()` 里 XDG Portal 深浅色（`color-scheme`）、强调色（`accent-color`）变化会触发延迟 `reloadTheme()`；`kimpanel`/Plasma 主题另有 watchdog。 | 无需调用；只作为“跟随系统”生效条件说明。 |

`reloadTheme()` 的选择逻辑：`themeName = (UseDarkTheme && isDark_) ? DarkTheme : Theme`；若当前 UI 是 `kimpanel` 则走 Plasma 特殊路径。应用主题文件后若 fcitx5 未运行，无需也无法重载，下次启动生效；若重载 D-Bus 调用失败但 fcitx5 正在运行，必须明确提示“文件已保存但未确认重载”，提供重试，不能谎称已生效。

## 6. 上游 t9skin / t9configui 皮肤能力审计

### 6.1 t9skin（Weasel 皮肤编辑器）

- 源码：历史临时副本 `.tmp/upstreams/xiaobai-t9/t9skin/t9skin/t9skin/{Form1.cs,Form2.cs,Program.cs,t9skin.csproj}`（已清理）。
- 读取（`Form1.cs:38,115-159`）：固定 `Application.StartupPath + "\\data\\weasel.yaml"`，按 `xiaobai:` 起始行偏移 `+2..+14` 取 **13 个颜色槽**（`text_color`、`back_color`、`shadow_color`、`border_color`、`hilited_text_color`、`hilited_back_color`、`hilited_shadow_color`、`hilited_candidate_text_color`、`hilited_candidate_back_color`、`hilited_candidate_shadow_color`、`candidate_text_color`、`candidate_back_color`、`candidate_shadow_color`）与 3 个阴影项（`shadow_radius`、`shadow_offset_x`、`shadow_offset_y`，`lines.First(l => l.Contains(...))` 正则替换）；颜色取末 8 位十六进制经 `Reverse()` 字节对重排为 `#RRGGBB` 供 WinForms 控件显示（只取 RGB 6 位，编辑器丢失 alpha 语义），写回时经 `ToHexValue`/`ReverseHex` 反向重排。
- 写回（`Form1.cs:241+`）：回写固定行与固定值格式，保存后 `Process.Start(StartupPath + "\\WeaselDeployer.exe", "/deploy")`；重置硬编码 13 色与阴影 `0/4/12`（实际是单主题原地重写，不是恢复默认文件）。
- 能力结论：仅单主题、Windows 固定路径、按行文本替换（无 YAML 解析/校验）、无多主题、无浅/深配对、无导入导出、无复制/删除/重置基线、无回滚、无预览、无 i18n；依赖 WinForms/WeaselDeployer，Linux 无对应物。

### 6.2 t9configui（T9 设置面板）

- 源码：历史临时副本 `.tmp/upstreams/xiaobai-t9/t9configui/t9configui/Form1.cs`（2416 行；已清理）。与外观相关的只有三处：登记/写预编辑显示策略（`PreeditMode 1/2` 写注册表与 `weasel.yaml`，`:198-262`）；`style/horizontal` 正则替换 `weasel.custom.yaml`（`:978-1002`）；`font_point` 改写 `weasel.yaml`（约 `:1930-1945`）。每项修改调用 `DeployNow()`。
- 皮肤相关缺口：没有主题列表/颜色/圆角/图片/布局参数/预览/导入导出；其“初始化”直接 `FileMode.OpenOrCreate` 重写 `%APPDATA%\Rime\weasel.custom.yaml` 为 `style/color_scheme: dota_2` 与 `style/horizontal: false`（`:1004-1020`），属于破坏式写入，不能照搬到用户配置。
- 上游 `weasel.yaml` 虽有 `round_corner`、`shadow_*`、`candidate_spacing`、`hilite_padding`、`color_scheme` 等外观/行为键，但这些是 Weasel 渲染键，fcitx5 classicui 中没有同名键；模型只映射实际存在的 classicui 能力，不把 Weasel 键名写进 fcitx 配置（映射边界见 `docs/tool-mapping.md` §7.3）。

### 6.3 能力差距与目标模型增量

| 能力 | t9skin / t9configui | fcitx5 classicui 原生 | 本设计目标模型 |
| --- | --- | --- | --- |
| 多主题/浅深配对 | 无 | 用户+系统多主题；浅/深槽 + portal 跟随 | 预设成对应用 + 受管主题库 + 系统/外部只读展示 |
| 圆角/投影 | Weasel 原生参数 | 无原生键，PNG 9-slice 可实现 | 应用侧生成 9-slice PNG（可导出、脱离工具仍生效）并诚实标注 |
| 逐项自定义 | 仅 13 色 + 3 参数 | 全部键可手写，无 UI | 分层表单覆盖全部原生键 + 图片组三态 + 字段级基线恢复 |
| 导入/导出 | 无 | 手拷目录/文件 | 自包含 `.t9skin/` 目录包，严格校验，不执行内容 |
| 复制/删除/重置/回滚 | 无（初始化覆盖） | 手动文件操作 | 受管主题复制/删除回退/基线重置/事务回滚/外部变更冲突检测 |
| 实时预览 | 无 | 改文件+重载，无接口预览 | 离线实时预览 + 可回滚的桌面真实预览 |
| i18n | 硬编码中文 | 主题元数据 I18NString | 元数据 `zh_CN`/`en` + 集中词条的界面文案范围 |
| 透明度/模糊 | Weasel 有 | 透明度靠 alpha；模糊仅 KWin | alpha 控制；模糊仅高级警示项，不承诺 DDE 可用 |
| 配置保留 | 破坏式重写 | SetConfig 整文件重写 | 键级 INI 修补，保留注释/顺序/未知键，首改快照 |

## 7. 目标皮肤设置模型

### 7.1 真值层与对象

- **真值层**：只有 `$XDG_DATA_HOME/fcitx5/themes/<id>/theme.conf` + 同目录 PNG 资源，以及 `$XDG_CONFIG_HOME/fcitx5/conf/classicui.conf`。模型不引入 fcitx 不识别的运行时依赖；状态目录仅用于管理。
- **对象**：
  - **预设模板（Preset）**：编译进设置模块的只读定义（ID、显示名/描述 i18n、图像生成配方与配色/几何参数、配对关系）；是模板，不是磁盘主题。
  - **受管主题（Managed Theme）**：位于用户 `themes/` 下、登记在 `.xiaobai-t9/state.json` 的目录；来源 `preset`（由预设物化或重置回预设基线）、`custom`（来自预设/系统的自定义副本）、`imported`（用户导入）。带 `baseline`（初始快照）、`recipe`（生成配方）、`digest`（上次写入内容摘要）。
  - **外部主题（Foreign Theme）**：未登记的已有用户主题、全部系统主题；只读展示/预览，可“复制为受管主题”，绝不原地改写或删除。
  - **草稿（Draft）**：编辑器内未落盘的完整主题配置 + 资源参数；离线预览只读草稿，不写盘。
  - **通用外观（General）**：`classicui.conf` 除 `Theme`/`DarkTheme`/`UseDarkTheme` 外的偏好（字体、布局、托盘、DPI 等）；与主题解耦。
  - **事务（Transaction）**：一次应用/编辑/删除/重置/导入/预览切换的原子操作单元，带写前备份与冲突检查。

### 7.2 内置预设（两套浅/深对）

预设显示名用统一词条：清朗/Qinglang、高对比/High Contrast。受管主题目录 ID 采用 `xiaobai-t9-<preset>-<light|dark>`（下表列名）。预设不改 `Font`/`MenuFont`/`TrayFont`、DPI 选项、`Vertical Candidate List`、`WheelForPaging` 与托盘选项。颜色为 `#RRGGBBAA`；边距简写 `A/B/C/D` 表示 L/R/T/B，`N×4` 表示四边同为 N。

| 项目 | 清朗·浅色 `xiaobai-t9-qinglang-light` | 清朗·深色 `xiaobai-t9-qinglang-dark` | 高对比·浅色 `xiaobai-t9-contrast-light` | 高对比·深色 `xiaobai-t9-contrast-dark` |
| --- | --- | --- | --- | --- |
| 画面风格 | 半透明浮层面板、8px 圆角、轻投影、蓝色选中 | 同几何深色 | 方角、纯黑/白、无投影、无生成图 | 同几何反色 |
| InputPanel 背景模式 | **生成** `panel.png`：R=8, W=1, 阴影 dx=0/dy=2/blur=4 `#00000033`, 填充 `#F7F9FCF2`, 描边 `#C9D2DF` | 生成 `panel.png`：同几何，填充 `#1D232BF2`, 描边 `#3A4553`, 阴影 `#00000066` | **原生**：`Image=`，`Color=#FFFFFF`, `BorderColor=#000000`, `BorderWidth=1`, `Margin=1×4` | 原生：`Color=#000000`, `BorderColor=#FFFFFF`, `BorderWidth=1`, `Margin=1×4` |
| `NormalColor` / `HighlightColor` | `#1B1F27` / `#1B1F27` | `#EEF2F8` / `#EEF2F8` | `#000000` / `#000000` | `#FFFFFF` / `#FFFFFF` |
| `HighlightBackgroundColor` | `#DDE8FFCC` | `#34527AC0` | `#E6E6E6FF` | `#333333FF` |
| `HighlightCandidateColor` | `#0B5FD0` | `#8FC4FF` | `#FFFFFF` | `#000000` |
| InputPanel 高亮模式 | **生成** `highlight.png`：R_h=4, W=0, 填充 `#DBE7FFCC`；`Highlight/Margin=6×4` | 生成 `highlight.png`：R_h=4, 填充 `#2C4B70CC`；`Margin=6×4` | **原生**：`Color=#000000`, `BorderWidth=0`, `Margin=4/4/2/2` | 原生：`Color=#FFFFFF`, `Margin=4/4/2/2` |
| `ContentMargin` L/R/T/B | 16/16/14/14 | 16/16/14/14 | 12/12/10/10 | 12/12/10/10 |
| `TextMargin` L/R/T/B | 8/8/4/4 | 8/8/4/4 | 8/8/4/4 | 8/8/4/4 |
| `FullWidthHighlight` / `PageButtonAlignment` | `True` / `Bottom` | `True` / `Bottom` | `True` / `Bottom` | `True` / `Bottom` |
| 翻页按钮 | 生成 `prev.png`/`next.png`（18×18 透明底箭头 `#5A6472`），`ClickMargin=2×4` | 同尺寸箭头 `#C3CBD6` | 原生无图（`Image=`，不显示；仍可滚轮/按键翻页） | 同浅色 |
| 菜单背景 | 生成 `menu-bg.png`：R=8, W=1, 填充 `#F7F9FCF7`, 描边 `#C9D2DF`, 阴影 dx=0/dy=2/blur=4 `#0000002E` | 生成：填充 `#1D232BF7`, 描边 `#3A4553`, 阴影 `#00000066` | 原生：`Color=#FFFFFF`, `BorderColor=#000000`, `BorderWidth=1`, `Margin=1×4` | 原生：`Color=#000000`, `BorderColor=#FFFFFF`, `BorderWidth=1`, `Margin=1×4` |
| 菜单高亮 | 生成 `menu-highlight.png`：R_h=4, 填充 `#DBE7FFCC`，`Margin=6×4` | 生成 R_h=4 `#2C4B70CC`，`Margin=6×4` | 原生 `Color=#000000`, `Margin=4/4/2/2` | 原生 `Color=#FFFFFF`, `Margin=4/4/2/2` |
| `Menu/NormalColor` / `HighlightCandidateColor` | `#1B1F27` / `#0B5FD0` | `#EEF2F8` / `#8FC4FF` | `#000000` / `#FFFFFF` | `#FFFFFF` / `#000000` |
| `Menu/Separator` | `#DCE3EC` | `#3A4550` | `#000000` | `#FFFFFF` |
| 勾选/子菜单 | 生成 `check.png`（16×16，`#1B1F27`）与 `arrow.png`（12×12，`#5A6472`） | 生成（`#EEF2F8` / `#C3CBD6`） | 原生 `CheckBox/Color=#000000`、`SubMenu/Color=#000000`（勾选为实心方块） | 原生前景 `#FFFFFF` |
| 菜单 `ContentMargin` / `TextMargin` / `Spacing` | 12×4 / 6×4 / 4 | 同左 | 8×4 / 5×4 / 6 | 同左 |
| `AccentColorField` | 不声明（未启用 portal 强调色） | 不声明 | 不声明 | 不声明 |
| `EnableBlur` / `BlurMask` / `ShadowMargin` | `False` / 空 / 按生成阴影自动算 L/R/T/B=4/4/4/6（见 7.4） | 同左 | `False` / 空 / `0×4`（可在高级编辑） | 同左 |

预设应用模式（严格对应 fcitx 原生语义，不做额外“模式”隐藏状态）：

- **应用配对（跟随系统）**：`UseDarkTheme=True`；`Theme=<浅色预设目录>`；`DarkTheme=<深色预设目录>`；三键同事务写入。
- **仅应用浅色/深色（固定）**：`UseDarkTheme=False`；`Theme=<所选颜色预设目录>`；`DarkTheme` 不变（不使用）。仅改这两个键。
- 预设模板本身不受删除影响；应用时若规范目录名被外部主题占用（系统或未登记用户目录），改用空闲后缀 ID 并在应用报告中写明实际目录名，绝不覆盖外部主题。

### 7.3 逐项自定义与字段映射

- **每个表单字段显式标注落点**：`classicui.conf:Font`、`theme.conf:[InputPanel] NormalColor` 等；读写键名拼写、枚举 token 与文件一致（包括 `HighlightCandidateColor` 这种实际键名与标签不同的情况）。
- **三层信息架构**（不隐藏原生键）：
  1. 常用：面板/高亮/菜单配色、图片组模式、圆角/描边/投影参数、翻页按钮、字体与候选方向（通用外观卡片）。
  2. 布局：`ContentMargin`、`TextMargin`、`FullWidthHighlight`、`PageButtonAlignment`、`Menu ContentMargin/TextMargin/Spacing`、overlay/offset 等。
  3. 高级原生键：托盘、DPI、`EnableBlur`/`BlurMask`/`BlurMargin`、`ShadowMargin`、`AccentColorField`、手动 `Image`/`ClickMargin` 等；每项展示限制与警告。
- **图片组三态**（输入背景、输入高亮、上/下翻页（各自成组）、菜单背景、菜单高亮、勾选、子菜单箭头共 8 组，逐组独立；`Separator` 图片只在高级原生区编辑）：
  - `生成`：由配方参数生成固定角色文件名的 PNG（`panel.png`、`highlight.png`、`prev.png`/`next.png`、`menu-bg.png`、`menu-highlight.png`、`check.png`、`arrow.png`），写入 `Image` 并自动维护 9-slice `Margin`（或翻页图 `ClickMargin`）；该组的 `Color`/`BorderColor`/`BorderWidth` 显示为“被 Image 覆盖，不生效”（仍写出规范值以备切回原生）。
  - `原生`：`Image=`，颜色/边框/`Margin` 生效；翻页组原生态等价于隐藏按钮。对勾选/子菜单，原生色是纯色形状而非图形符号，界面要示意。
  - `自定义 PNG`：用户选择本地 `.png`，校验后复制进主题目录并重命名为安全文件名（如 `custom-<role>-<hash>.png`），设置 `Image` 与 `Margin`（翻页组 `ClickMargin`）；原文件所有引用均以新副本为准。只接受 PNG、单文件≤2 MiB、尺寸≤4096×4096；拒绝符号链接与非法文件名。`Color` 等同样标注忽略。
- **可编辑字段与默认/基线**：
  - 受管主题的每次“应用”都从完整草稿生成**完整规范化 `theme.conf`**（包含所有已知键；按节分组、官方键名、规范格式），不保留手写注释或未知键（导入时的未知键在导入报告里列出并丢弃；这是自包含与跨版本一致性的取舍）。
  - 字段“恢复此字段”取**该主题基线**对应值：预设来源 → 预设定义；自定义/导入/复制来源 → 物化时的初始快照。基线保存在 `.xiaobai-t9/baselines/<id>/`。
  - 外部只读主题不允许编辑；用户点“自定义”或“复制”时先解析/物化完整主题（含资源）到新的受管 ID，再编辑副本；系统/外部主题的任何字段保持只读对照。
  - 校验（应用侧，不宣称 fcitx 限制）：颜色 `#RRGGBB[AA]`；边距 0–96；圆角 0–32；描边 0–8；阴影模糊 0–16、偏移 -16–16；`BorderWidth ≤ min(四边 Margin)`（原生模式不满足时阻止保存并提示，或提供“应用到合规值”）；`Image`/`Overlay` 必须是主题目录内已存在的 PNG（自定义/导入图片组由工具管理）；枚举只写规范 token；字符串去控制字符。
- **字体与通用外观编辑**：`Font`/`MenuFont`/`TrayFont` 等仅通过通用外观卡片写入 `classicui.conf`，与“应用预设/主题”分离。编辑后同样走键级事务与重载；预览包含草稿通用外观时可单独开启。
- **默认值来源**：如需把导入主题的某字段恢复到“fcitx 上游默认”，只作为显式“恢复 fcitx 默认值”操作显示其值（来自 3/4 节表），不覆盖主题基线；正常“重置主题”回到基线。

### 7.4 生成资源配方（内置预设与自定义生成共用）

生成器实现“圆角+描边+投影”页面的可复现 9-slice PNG；这是应用侧素材生成，**不是新增 fcitx 配置键**。

- 参数：填充色 RGBA、描边色+宽度 `W`、圆角 `R`、投影 `dx/dy/blur/color`（可选）。
- 外扩量：`sL = blur + max(0,-dx)`，`sR = blur + max(0,dx)`，`sT = blur + max(0,-dy)`，`sB = blur + max(0,dy)`；`P = max(sL,sR,sT,sB)`。
- 9-slice 边距 `M = R + W + P`（四边相同；若 R/W/阴影均 0 则无需生成）。画布最小中心区 16px，即 `S = 2M + 16`；PNG 为直通 alpha、sRGB。页面外观遵循：透明外扩区绘制模糊投影 → 圆角矩形填充 → 圆角描边；四角不变形。
- 写入主题：`Image=<role>.png`，`[InputPanel/Background] Margin=M×4`（或 `[Menu/Background] Margin`）；`ShadowMargin` 在生成模式下自动写 `{L=sL,R=sR,T=sT,B=sB}`（仅 X11 定位用途，可在高级覆盖）；`Overlay` 不生成、留空。
- 高亮/菜单高亮：无投影（`P=0`）；默认 `R_h=max(0,R-4)`（R=8 时为 4），`W_h=0`（可选 1）；`Margin M_h = R_h + W_h + 2`（预设 8→6），同一字段既作 9-slice 切图边距又作高亮四周扩展，二者必须一致（这也是 7.2 中高亮 Margin=6×4 的来源）；`HighlightClickMargin` 默认 0。`M_h` 同时让选中候选背景有柔和内边距，`TextMargin` 仍控制文字自身留白。
- 翻页箭头：`18×18` 透明底，用当前文字色绘制 2px 线条折线；只写 `PrevPage/Image=prev.png`、`NextPage/Image=next.png`、`ClickMargin=2×4`。
- 勾选/子菜单：`check.png` 16×16、`arrow.png` 12×12，透明底纯色符号；写入 `CheckBox/Image`、`SubMenu/Image`，其余颜色参数保留规范值。
- 生成资源随“重置主题到基线”重建、随“删除主题”进备份；配方参数变更时重新生成，不保留旧孤立资源（新主题目录原子替换）。

### 7.5 主题生命周期

| 操作 | 规则 |
| --- | --- |
| 物化预设 / 应用 | 校验目录 ID（`[a-z0-9][a-z0-9._-]{0,63}`；预留 `xiaobai-t9-preview-*`、`.xiaobai-t9`；与系统/外部冲突时分配 `-2` 等后缀）；在 staging 生成完整目录→备份→原子换入→按 7.2 更新 `classicui.conf` 绑定键→重载；记录 origin/baseline/recipe/digest。 |
| 复制 | 受管主题复制到新受管 ID（新显示名 `"<名> 副本"`，新基线=复制时快照）；只读系统/外部主题经“复制为自定义”解析其有效配置与 PNG 资源后写入受管 ID，非 PNG 或缺失资源则明确报错中止，不降级造主题。 |
| 删除 | 仅受管主题。若正被 `Theme` 或 `DarkTheme` 引用，在同一事务内先改绑引用槽：优先改绑同族配对预设（若存在），否则 `Theme→default`、`DarkTheme→default-dark`；即使 `UseDarkTheme=False` 也清除 `DarkTheme` 悬空引用。再把目录移入 `.xiaobai-t9/backups/<tx>/deleted/`（同文件系统 rename）、从登记表移除，可随事务回滚恢复。若文件被外部改过（digest 不符）先提示，不静默毁改。外部/系统主题不可删除。 |
| 重置 | “恢复字段”取基线对应值；“重置主题”将全部 `theme.conf` 与资源恢复为基线快照并重新生成派生资源（若有），先备份、后原子替换；若该主题正激活则重载。 |
| 应用 / 保存编辑 | 先算完整草稿并校验，生成 staging 资源，备份旧目录与 `classicui.conf` 原行，再换入目录、键级写配置、重载。若仅编辑非激活主题，可只换主题目录，不写 `classicui.conf`、不重载（仍记录事务）。 |
| 外部变更检测 | 每次打开/提交先比对主题目录哈希与 `classicui.conf` 中受管键的当前值/文件摘要与上次写入值；若被 fcitx5-configtool 或用户手改，显示差异并中止覆盖（冲突选择：放弃本工具草稿/另存新主题/对主题强制覆写但配置键冲突需确认），绝不静默吞掉外部修改。 |
| 导入 | 选择用户主动指定的 `.t9skin/` 目录包或旧主题文件夹（只读取）。目录包要求 `skin.json`（见 7.6）+ `theme.conf` + 相对 PNG 资源；校验格式版本、清单/大小/哈希、禁止符号链接与路径穿越、仅 PNG、`Image`/`Overlay` 必须为本包内文件名，主题名/枚举/颜色/边距合法，未知键报告并丢弃；报告检查结果后导入为**新受管 ID**（不覆盖任何已有/系统主题），保存基线并可选立即应用。旧主题文件夹无 `skin.json` 时按同规则净化导入并标注“直接导入”。 |
| 导出 | 选择主题（受管或外部用户主题）和用户选择的目标文件夹；生成 `<id>.t9skin/` 目录包（`skin.json`、规范化的完整 `theme.conf`、被引用/生成 PNG、SHA-256 清单）。只写用户选择的导出目录，不写其它路径；若目标位于 `$XDG_CONFIG_HOME/fcitx5` 或 `$XDG_DATA_HOME/fcitx5/themes` 内则拒绝（避免被 fcitx 当作主题/配置扫描）。导出不包含备份/状态。 |

**列表与只读展示**：主题库分组显示“内置预设”（模板，浅/深成对）、“我的主题”（受管，带来源与激活徽标）、“系统主题”（只读）、“其他用户主题”（未登记，只读）。系统主题与未登记主题永远可预览/复制，不可直接编辑、重置或删除。

### 7.6 导入/导出目录包（`.t9skin/`）

```
<theme-id>.t9skin/
  skin.json          # format: "xiaobai-t9-skin", version: 1, schemaVersion: 1,
                     # sourceThemeId, name/description i18n, assets[{file,sha256,size}],
                     # generator recipe (可选，用于继续生成资源), createdAt
  theme.conf         # 规范化完整主题（全部已知键显式写出，无未知键）
  *.png              # 仅被 theme.conf 引用或配方引用的 PNG 资源
```

选择目录包而非 zip：不引入解压依赖与 zip 路径穿越面，内容可直接人工审阅；校验清单哈希即可。以后若要单文件封装，只改外层容器，不改内部语义与安全校验。所有导入内容只作为数据解析（绝不执行、不写注册表、不触发网络），主题配置写入新 ID 的目录；`theme.conf` 最大 64 KiB、总计≤5 MiB、≤64 个资源，单 PNG≤2 MiB/4096×4096。

### 7.7 事务、备份与回滚

- 事务日志按序记录：操作类型、受影响主题目录与文件哈希、`classicui.conf` 中被改键的**原始行/值/存在性**、写前备份路径、时间；状态写入 `.xiaobai-t9/state.json`（原子替换，0600）。
- 每次写盘前备份到 `.xiaobai-t9/backups/<tx-id>/`（旧 `classicui.conf` 字节副本、受管主题目录副本或移入的 `deleted/`、旧 `state.json`）；新文件生成在 `.xiaobai-t9/staging/<tx-id>/`，同文件系统 rename 原子换入并 fsync。备份保留最近 20 个事务/总量 20 MiB，超限时从最旧非“原始快照”事务起裁剪并在 UI 明示；删除主题的备份在裁剪前可被用户手动导出。
- 回滚单事务 / 回滚全部本工具修改：
  - `classicui.conf`：按记录只恢复该事务涉及的键；若某键当前值已被外部改动（与事务写入值不同），标冲突不覆盖，逐键让用户确认。恢复“原不存在”的键时删除该键对应行；若文件原本不存在且回滚后无工具键且无其他内容，才删除文件。
  - 主题目录：只有当前目录哈希等于事务写入值（未被外部改动）才恢复/移出备份；被改动则冲突提示。回滚全部时反向重放事务，并最终删除由工具创建的全部受管主题、恢复最初 `classicui.conf` 受管键；不删除外部/系统主题，不触碰非受管键。
  - 回滚后按 5.2 重载；失败则提示并保留备份与状态，不谎报完成。
- **“恢复 fcitx 默认”不在自动回滚里冒充**：用户想回到上游默认外观时显式选择系统主题 `default`/`default-dark`（作为一次普通绑定事务，同样可回滚）。

### 7.8 实时预览逻辑

**A. 离线实时预览（默认，始终可用）**

- 纯内存草稿 → 预览渲染器，不写任何文件、不调用 D-Bus；输入/调整后防抖约 100ms 重绘，取消过期计算；切换浅/深仅切换预览配色（不改变系统主题）。
- 渲染范围：按 4.3 的实际布局公式绘制输入窗（预编辑含高亮片段与光标、横/竖候选行、选中候选的高亮/文字、翻页按钮仅在图片有效时显示、圆角/投影/9-slice 使用同一配方生成的内存图）、菜单示例（普通/选中/勾选/子菜单/分隔条），并展示托盘文字图标/菜单字体说明。尺寸/边距/9-slice/高亮位置应与 fcitx 公式一致；字体度量用本地 Qt 字体近似 Pango，界面标注“本地近似预览，字形与 DPI 以桌面真实效果为准”。不模拟 KWin 模糊。预览区域实时显示实际数值（窗口内边距/字号/选定键），让“TextMargin 影响候选间距”“无图片则翻页按钮不显示”等约束可见。
- 草稿采用完整解析后主题（字段缺失按系统叠加/默认规则解析，仅用于预览），主预览同时可切到只读对照主题；缺少可渲染示例数据时显示原因，不显示假控件。

**B. 桌面真实预览（显式按钮，可回滚）**

- 适用条件：fcitx5 运行中、会话总线可用、当前 UI 使用 classicui；否则按钮禁用并说明原因（文件仍可保存，下次启动生效；不自动启动输入法或切换 UI）。不进行键盘注入，也不替用户触发候选，只应用主题，由用户在真实输入框打字观察。
- 启动预览：
  1. 在 `.xiaobai-t9/state.json` 标记 `preview = {active:true, token, snapshot}`；快照当前受管键原始值/存在性（`Theme`/`DarkTheme`/`UseDarkTheme`，若用户勾选“含通用外观”再加对应键）。
  2. 生成临时预览主题目录 `themes/xiaobai-t9-preview-<token>-light`/`-dark`（完整 theme.conf 与 PNG），原子换入用户 themes；不改动任何正式受管主题（预览临时目录由状态记录，结束即删除）。
  3. 临时设置绑定：按预览选择固定浅/深则 `UseDarkTheme=False` 且 `Theme=xiaobai-t9-preview-<token>-<color>`；预览配对跟随系统则写浅/深两槽并保持 `UseDarkTheme=True`；若同时勾选通用外观草稿，键级合并写入并记录原行。
  4. 调用 `ReloadAddonConfig("classicui")`；成功后显示持续横幅“桌面预览中（临时修改）— 结束并还原”。失败立即按快照回滚文件并报告。
- 预览编辑更新：离线预览实时更新；桌面预览不随每次按键重载，仅在显式“刷新桌面预览”或结束“应用”时重新生成并重载，避免输入过程中频繁打断/闪烁。
- 结束/崩溃恢复：结束预览 → 按快照键级恢复（仅当当前值仍等于工具预览写入值；外部改动则标冲突提示）→ 删除预览主题目录 → 重载 → 清除 `preview` 标记。应用关闭时若仍处于预览，默认先结束预览并还原（用户确认）；应用启动时若发现遗留 `preview.active`（上次崩溃/被杀），先提示并按同一逻辑还原，再允许正常使用。预览事务不计入用户正式历史，但紧急还原结果要报告。
- 若当前活动 UI 非 classicui（如 kimpanel/Plasma 主题路径），桌面预览禁用或明确只解释“当前 UI 不走 classicui 主题”。

## 8. 路径、写入与既有配置保留规则

### 8.1 允许写入的位置

1. 配置：`$XDG_CONFIG_HOME/fcitx5/conf/classicui.conf`（`XDG_CONFIG_HOME` 未设/空则 `$HOME/.config`）。
2. 主题：`$XDG_DATA_HOME/fcitx5/themes/`（未设/空则 `$HOME/.local/share`）下的：
   - 受管主题目录 `<id>/theme.conf` 与其引用的 PNG；
   - 隐藏管理目录 `.xiaobai-t9/`：`state.json`、`baselines/`、`recipes/`、`backups/`、`staging/`、`preview/`（预览临时元数据）。该目录无根 `theme.conf`，不会被 classicui 主题枚举显示。
3. 显式用户选择的导入源（只读）与导出目标（仅写用户选定文件夹，且不得位于 `$XDG_CONFIG_HOME/fcitx5` 或 `$XDG_DATA_HOME/fcitx5/themes` 内）。
4. 开发/验证脚本的临时产物只写仓库 `.tmp/`；产品运行时的临时/暂存只写 `.xiaobai-t9/staging|preview/`，不写 `/tmp` 或 `/usr/share`。

**路径解析与防护**：

- XDG 环境变量为空/未设按默认；若设置为**相对路径**则拒绝写入（XDG 规范要求忽略相对路径；fcitx `StandardPath` 却会原样使用，直接照写会与 fcitx 实际位置分叉）。`HOME` 也未设时报错不猜。目录解析后必须在当前用户可写范围；以当前用户身份运行，禁止 root/pkexec 写入或 `chown`。
- fcitx 还支持 `FCITX_CONFIG_HOME`/`FCITX_DATA_HOME` 覆盖对应根目录：若非空且与按 XDG 规则得到的目标不同，禁用落盘并说明原因（可在用户取消覆盖后重试），避免“写了 XDG 路径但 fcitx 读另一处”；若为空/相同则允许。
- 禁止写 `/usr/share`、`/usr/share/fcitx5`、包目录或任何系统主题；不改 `fcitx5/profile`、`config`、Rime/Onboard/其他 addon 配置。
- 符号链接：`XDG_CONFIG_HOME`/`XDG_DATA_HOME` 根自身可为用户已有的符号链接（按用户配置解析）；其下的 `fcitx5/themes`、受管主题目录、`classicui.conf`、`theme.conf`、PNG 不得是符号链接；打开/创建时以 `O_NOFOLLOW`、目录 fd 与 `lstat` 校验解析后仍在目标根内，拒绝路径穿越/越界。父目录按需安全创建：`themes` 与受管主题目录 `0755 & ~umask`，`theme.conf`/PNG 及新建 `classicui.conf` 为 `0644 & ~umask`；`.xiaobai-t9/` 管理目录 `0700`、状态/备份 `0600`；既有 `classicui.conf` 保持原权限与属主。若 `classicui.conf` 是符号链接，拒绝写入并提示，不替换该链接。
- 所有写入先写同目录临时名（`.xiaobai-t9/staging/...` 内或目标目录内隐藏临时文件）→ fsync → rename；目录替换用“旧目录先 rename 入备份、新目录 rename 到位”，失败即按备份恢复。状态文件同样原子替换。

### 8.2 `classicui.conf` 键级修补（保留用户既有配置）

- **绝不整文件序列化重写**（不用 `SetConfig`/`setSubConfig`），而是按行定位目标键：保留所有未改行的原始字节（注释、空行、顺序、重复键历史、未知键、引号风格、行尾风格与 BOM 若存在）。仅替换最后一个生效键的值；键原本不存在时在文件末尾按 fcitx INI 规则追加（字符串含空格时加双引号并转义，Color 规范 `#rrggbb[aa]`，bool `True`/`False`，int 十进制）。保留原文件换行风格。
- 只修改本次用户操作真正涉及的键：皮肤预设默认只动 `Theme`/`DarkTheme`/`UseDarkTheme`；字体/布局/托盘/DPI 仅在用户编辑对应通用外观字段时写入；**首次修改时把每个受管键的原始存在性/值/行快照进状态**。未触及的键（含未知键）保持字节不变。
- 解析失败/结构异常（无法安全识别注释与引号、非法 UTF-8、非普通文件）→ 拒绝写入并显示原因；不做“尽力重写”。受管键若出现重复定义，按 fcitx 生效值（最后一个）展示并只改生效行，同时在应用报告提示重复键。
- 写入前重新读取并比对当前值与上次写入值/文件摘要；任何受管键或主题目录被外部程序（如 `fcitx5-configtool`）改动时报告冲突，要求重新加载或明确确认；不静默覆盖。
- 写入后调用 `ReloadAddonConfig("classicui")`；若 fcitx5 未运行时只需保存（下次启动生效，UI 明示）；若调用失败且正在运行，提示重试并保留事务状态。
- 仅绑定到已存在的合法主题目录 ID（用户或系统枚举）；不写空值、路径分隔符/`..`、绝对路径。`UseDarkTheme=True` 但 `DarkTheme` 指向不存在主题时，仍按 fcitx 语义退回默认外观，但 UI 要警告并建议修复。

### 8.3 与 fcitx5-configtool 共存及运行边界

- `fcitx5-configtool` 等工具可能通过 `SetConfig` 整文件重写 `classicui.conf`（丢注释）或自行创建主题；本工具以摘要/值比对检测外部变更，不假设独占；发现外部重写时刷新基准并告知，不把旧快照强盖回去。
- fcitx4 环境无 classicui：本模块不写 fcitx4 配置；`SkinStore` 将“当前输入法框架不是 fcitx5”作为阻断项，界面只读/禁用保存与应用。UOS 20 真桌面已核验皮肤页渲染与禁用态（fcitx4 无 classicui，未写 fcitx4 配置）。
- 不自动启动 fcitx5、不调用按键注入、不改系统键盘布局/NumLock；屏幕键盘和输入法切换仍由现有控制中心各自功能负责。
- 卸载/删除 `.xiaobai-t9` 后，已生成主题仍是普通用户主题（`theme.conf`+PNG）；`classicui.conf` 仍正常；只丢失复制/重置/回滚能力。卸载工具不应自动删除用户主题或经典配置键。

## 9. i18n 文案范围

当前仓库已有 Qt Linguist 翻译流水线：翻译源为 `linux/translations/t9-settings_{zh_CN,en_US}.ts` 与 `t9-installer_{zh_CN,en_US}.ts`，`t9-update-translations` 目标用 `lupdate` 提取，`T9_BUILD_TRANSLATIONS=ON` 用 `lrelease` 生成 `.qm` 并安装到 `share/t9linux/i18n`，应用经 `t9::i18n::installTranslator` 按 `--lang`/`T9_LANG`/系统 locale 加载（设置与安装器界面均使用 `tr()` 维护中英双语，见 `README.md`、`docs/verification.md` §3.3）。皮肤模块须按下面边界收敛文案，不得在逻辑中散落双份字符串：

1. **必须双语（`zh_CN` + `en`）并写入主题元数据，由 fcitx 按 locale 选择**：
   - 受管主题 `Metadata/Name`、`Metadata/Name[zh_CN]`、`Metadata/Description`、`Metadata/Description[zh_CN]`；默认 `Name` 为英文回退，`[zh_CN]` 为中文；元数据里的 `Version`/`Author` 不翻译。
   - 内置预设显示名/描述在设置模块与 `theme.conf` 中共享同一组词条：`Qinglang`/`清朗`、`Qinglang Light`/`清朗·浅色`、`Qinglang Dark`/`清朗·深色`、`High Contrast`/`高对比`、`High Contrast Light`/`高对比·浅色`、`High Contrast Dark`/`高对比·深色`，以及各自一句话描述。
   - 用户输入的显示名/描述：作为用户数据保留原语言；若用户只填一个名称，同时写 `Name` 与 `Name[zh_CN]`（或 `Description` 同理）避免切换 locale 后列表显示英文占位；UI 明确标注“用户自定义名称不自动翻译”。
2. **界面文案范围（集中词条 ID，至少中文落地；若引入本地化加载则同时提供 en）**：预设卡片/描述/模式按钮（应用配对、仅应用浅色/深色、自定义）；主题列表分组/来源徽标/激活徽标/只读原因；编辑器全部字段标签、单位、示例、联动提示（如“被 Image 覆盖”“仅竖排生效”“TextMargin 同时影响候选间距”“无背景图时纯色边框需 Margin ≥ BorderWidth”）；图片组三态与生成参数；复制/删除/重置/回滚/导入/导出/刷新/桌面预览/结束预览及确认对话框；校验错误、冲突报告、路径/环境阻断原因、备份裁剪与事务结果、外部修改提示；预览中的示例文字（可用本地化示例串）；托盘/菜单/KWin 限制徽标；空态与无权限态。
3. **不翻译（协议/数据层标识）**：配置键名与节名（如 `HighlightCandidateColor`、`FullWidthHighlight`）、枚举落盘 token（`Last Candidate`、`Top Left`、`Bottom`）、颜色/字体串、主题目录 ID（`xiaobai-t9-qinglang-light` 等）、图片文件名、INI 转义、D-Bus 名称/路径、键盘路由词与 IPC 字段；高级界面可以“本地化标签 + 原键名”并列显示，但写入文件只能英文规范值。
4. **实现建议（保持当前项目基线）**：新增一个词条表（ID→`zh_CN`/`en`）由设置 UI 与主题写出共用，启动时 `LANG`/`LC_MESSAGES` 为 `zh_CN`/`zh_*` 用中文，其余已支持 locale 用英文并回退中文（与现有界面中文基线一致）；首版若暂未接运行时切换，也要把词条集中 ID 化并保证 `theme.conf` 的 `zh_CN`/`en` 元数据正确，不宣称已有完整英文界面。文档/README 的英文概述在皮肤功能真正实现时再同步，当前只更新本文与 tool-mapping 交叉引用。

## 10. 落地验收建议与边界

- **不修改任何现有实现作为本任务产物**：未来皮肤实现须新增独立单元测试：INI 键级修补（注释/未知键/顺序/重复键/引号/换行保留、非法输入拒绝）、完整主题序列化并经 fcitx 5.1.12 解析回读、生成 PNG 9-slice 几何、目录 ID 与导入导出路径穿越/符号链接攻击用例、事务回滚与外部变更冲突、导入包校验、`FCITX_*` 覆盖/相对 XDG 路径阻断、`ReloadAddonConfig` 失败降级。测试全部隔离 XDG/HOME，仅写 `.tmp/`，不触碰真实用户配置与 `/usr/share`。
- **真实加载验收**须在隔离 XDG 目录中由 fcitx5 读取生成主题验证（`Name` 本地化、主题加载、9-slice 圆角/阴影、翻页按钮仅在两图有效时出现、`TextMargin`/`ContentMargin` 尺寸、高对比原生模式），不得用假截图或键盘注入替代；真实桌面预览需要人工在真实桌面会话观察并确认退出/崩溃恢复。
- **范围边界**：不引入自绘候选窗（ceui 不迁移）、不移植 Weasel `weasel.yaml` 键、不承诺 KWin 模糊在 DDE 可用、不支持 fcitx4 验证、不提供托盘位图自定义、不提供候选网格/动画；`fcitx5-configtool` 可作为系统已有入口保留，但本模型不依赖它写入。
- 本文与 [`docs/tool-mapping.md`](tool-mapping.md) 的关系：`tool-mapping.md` §2 的 `t9skin` 行与 §7.3 记录“由控制中心皮肤页替代”的现状并链接到本文；本文定义皮肤模块的能力依据、路径与保留规则。已实现范围与未实机验收边界见 [`docs/control-center.md`](control-center.md)。
