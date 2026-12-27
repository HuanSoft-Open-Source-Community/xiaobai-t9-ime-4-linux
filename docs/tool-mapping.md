# 上游 Windows 配套工具审计与 Linux 首版重构映射

本文回答三个问题：上游除 Weasel 本体外的配套工具各自做了什么、Linux 重构用什么替代、哪些能力在首版明确不做。所有结论都基于只读源码审计与宿主 rootfs（`/run/host/rootfs`）实测；未运行 Windows 二进制、未修改上游副本、未修改宿主系统配置。

## 1. 审计范围、依据与限制

- **上游只读副本**：历史临时路径 `.tmp/upstreams/xiaobai-t9`（来自 `xiaobait9-2025.11.24` 源码包；审计结束后已清理，仅保留 `.tmp/upstream-xiaobai-t9-LICENSE.txt`、`.tmp/upstream-xiaobai-t9-README.md` 供核对）。审计对象：`t9keyboard/`、`numkeyboard/`、`t9configui/`、`helpme/`、`t9s2t/`、`ceui/`、`t9skin/`，以及它们依赖的 `output/data/*.yaml`、`output/data/lua/*.lua`、`output/rime.lua`、`output/install.nsi`、`output/rime-install-config.bat`。
- **复用现有 Rime，不替换系统引擎**：部署器与工具直接调用宿主已有的 `fcitx5-rime` / `fcitx4-rime`、librime 与 `rime_deployer`；默认构建不编译 Rime。仓库除 Xiaobai T9 方案文件（`scheme/`）与部署/配套工具外，随包提供在 UOS 20 上预构建的 fcitx4 Rime Lua 运行库（`linux/vendor/rime-lua/`：librime 1.4.0 + librime-lua d284336 + Lua 5.3.6 + fcitx-rime 0.3.2），仅由安装器/`t9-onboard` 部署到当前用户 `$XDG_CONFIG_HOME/fcitx/lib` 与 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json`，不替换系统库目录，fcitx5 环境跳过。
- **Linux 侧运行依据**：宿主 rootfs 中实际安装的 Deepin 25 组件：`onboard 1.4.1.1-deepin9`、`fcitx5 5.1.x`、`fcitx5-rime 5.1.10-2deepin1`、`rime_deployer/rime_patch`、`librime-plugin-lua`、`fcitx5-configtool`、`fcitx5-remote`。命令与接口均在该环境实测（只读探测），详见各节“依据”。UOS 20 原机验证环境（alpha1-3 t3，2026-12-26，172.16.83.128；历史 alpha1-2 真机 192.168.4.14）为 Qt 5.11.3 / DTK 5.6.16 / fcitx 4.2.9 / onboard 1.4.1.23 / librime 1.4.0（真桌面 X:0、`QT_QPA_PLATFORM=xcb`、DXCB extents `1,1,1,1`；t17 收尾记录见 `docs/verification.md` §13.3，alpha1-2 见 §15，历史 §7）。
- **限制**：
  - Windows 工具只做了源码静态审计，没有在 Windows 上运行对照。
  - 宿主 rootfs（Deepin 25）中没有 fcitx4 的可执行文件与包；fcitx4 与 Qt5/DTK5 路径已在 UOS 20 原机 172.16.83.128 工作树（`master-uos-v20`，`.tmp/uos-v20`，Qt 5.11.3 / DTK 5.6.16 / fcitx 4.2.9 / glibc 2.28）完成 `T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON` Ninja 全量构建、CTest 28/28（alpha1-3 真机 7215 checks，见 `docs/verification.md` §16.2；历史 alpha1-2 7189 checks 见 §15；t17 收尾历史 127/127 步、7056 checks 见 §13.3）、真实 DDE fcitx4 运行状态/重载与 status0 夹具复核（§16.3）、历史真机 Rime 部署事务验证、真桌面标题栏/页面核验与随包 Rime Lua 运行库探针验证（见 §13.3、§15、§16；历史 §7、§12、§10.4），主树 Deepin 25 环境未运行 fcitx4（判定由单元测试覆盖）。
  - `onboard` 已在 UOS 20 真桌面验证用户布局加载与工具栏 `move` 拖动（t10，`.tmp/uos-transfer/t10-onboard3.log`），其余按键点击、真实输入焦点下的输入与 `gsettings` 默认布局持久化仍待真实桌面会话验证；隔离 XDG 下的安装/部署/输入探针与 GUI 验证结果见 `docs/verification.md`。本文主要记录上游源码/接口审计事实。

### 1.1 安全与合规硬约束（用户确认）

- **本项目不拦截、不监听、不重写、不合成系统键盘事件**：代码、脚本与配置中禁止全局低级键盘钩子（WH_KEYBOARD_LL 的 Linux 等价物）、evdev/uinput、XRecord/XGrabKey、XTest、xdotool/ydotool/wtype、keyd/kanata/interception、udev hwdb、setxkbmap/xmodmap 等；不读取 `/dev/input` 或物理设备节点。
- **键盘映射只做声明式配置**：Rime 方案通过 `key_binder` 与用户目录 custom patch 生效；屏幕键盘使用 onboard 用户布局（`$XDG_DATA_HOME/onboard/layouts/xiaobai-t9.onboard` + `xiaobai-t9.svg`）。这些文件透明、可审计、可回滚，不修改共享 `/usr/share` 数据。
- **不模拟按键、不切换系统键盘锁**：不调用 XTest/xdotool 等模拟输入，不自动开关 NumLock/CapsLock，不以 root/pkexec 进行按键映射。屏幕键盘按键由用户在 onboard 界面主动触发，属于 onboard 自身正常功能；物理小键盘在 NumLock 开启时由 Rime `key_binder` 处理 `KP_*`。
- 控制中心内置托盘（与 `t9-settings` 同进程）只通过 `OnboardAdapter` 调用会话 D-Bus `Show`/`Hide`/`ToggleVisible` 与打开控制中心，不监听、不拦截、不合成任何键盘事件。
- 诊断与修复只调用有文档的只读查询或用户确认的输入法/部署接口（`fcitx5-remote`、fcitx5-rime D-Bus、`rime_deployer --build`、`onboard` 启动/显示及用户设置）。

## 2. 结论速览

| 上游工具/组件 | 上游职责 | Linux 首版落点 | 首版结论 |
| --- | --- | --- | --- |
| `t9keyboard` | Windows 屏幕九宫格键盘（WinForms）+ 全局低级键盘钩子按键重映射 | **onboard** + 自定义 T9 用户布局（`xiaobai-t9.onboard` + 配套 SVG），由控制中心启动/切换 | **已适配**：实现屏幕九宫格输入与翻页/翻选/退格/确认（32 键：9 个候选键 + 工具栏 `settings`/`move`/`hide` 与九宫格/方向键区）；`t9-onboard` 启动前自动把布局（以及 fcitx4 下的随包 Rime Lua 运行库）部署到用户目录，并可显示用户设置的背景图；UOS 20 真桌面已验证加载用户布局与 `move` 拖动；物理小键盘 NumLock-off 钩子改键、长按 0 语音、自绘浮窗与 Win+Space **首版不做**；显隐切换由控制中心内置托盘经 Onboard D-Bus 提供，不使用全局键盘钩子 |
| `numkeyboard` | 针对特定 USB 小键盘（VID `32C2` / PID `0012`）的 WH_KEYBOARD_LL 硬件改键与功能键映射 | 物理小键盘输入直接交给 **Rime `key_binder`**（`KP_*`）+ 自定义 onboard 布局提供功能键；控制中心只展示按键与启动/诊断信息 | **首版不做硬件改键**；小键盘按键语义已由 Rime 方案原生覆盖；硬件驱动级重映射、长按/三击、语音键、鼠标键、提权自启**明确范围外** |
| `t9configui` | WinForms 设置面板，直接改 schema/weasel/custom.yaml、写注册表与 `bmzs.txt` | **控制中心 GUI**（DTK/Qt/C++）：读取环境状态，通过用户目录 `custom.yaml` patch 与 `bmzs.txt` 实现等价设置，部署后生效 | **已重构**：控制中心 T9 设置页实现全部受管键（选词记忆、短语组合、编码提示、编码展示、候选数量、超四字联想、emoji、颜文字、19 组模糊音、多一码、7 键分隔/筛选、方向键光标/翻页）与恢复默认；事务化写入用户目录 `xiaobai_simp.custom.yaml`/`default.custom.yaml`/`bmzs.txt`，离线只读；Weasel 外观/注册表项不照搬 |
| `helpme` | WinForms 新手教程：拉起语音/小键盘、Win+Space、模拟输入 `64486` 的 6 步导览 | 控制中心的 **“诊断与修复”** 面板 + 首次使用引导文本；调用真实接口（fcitx5-remote、Rime 部署、onboard、fcitx5-rime D-Bus） | **已重构**（离线 21 项 / 在线 23 项只读诊断 + 7 个修复动作，含部署随包 Rime Lua 运行库）；Win+Space、鼠标覆盖层、Windows 键盘模拟**不迁移** |
| `t9s2t` | .NET 4.8 托盘语音输入：NAudio + sherpa-onnx，按住 Ctrl+Alt+D 说话，识别后粘贴上屏 | 首版没有可用 Linux 语音引擎/模型资产与授权验证 | **首版范围外**（不提供假按钮；文档明确说明） |
| `ceui` | README 称“候选词弹窗”，实际源码只枚举 Windows 键盘布局/IME 名称 | Linux 候选界面由 **fcitx5 classicui + Rime** 提供 | **不迁移**；候选 UI 不属于本项目重写范围 |
| `t9skin` | Weasel 肤色编辑器（编辑 `weasel.yaml` 的 `xiaobai` 配色并调用 WeaselDeployer） | 控制中心**皮肤页**管理 fcitx5 classicui 用户级主题并支持自定义软键盘（Onboard）背景图；能力审计与设置模型见 [`docs/skin-audit.md`](skin-audit.md) | **由皮肤页替代**：不迁移 Weasel 编辑器与 `weasel.yaml` 键名；不伪造皮肤编辑器 |
| Weasel 本体与 `install.nsi` | Windows 输入法服务 + NSIS 安装器 + 注册表 | 本项目不移植 Weasel；Linux 由 **fcitx5-rime** 承载 Rime 方案，安装由一键部署工具完成 | **不迁移**；相关配置键只在 `t9configui` 映射中说明去向 |

## 3. t9keyboard → onboard

### 3.1 上游事实

- 入口 `output/t9keyboard/t9keyboard/Program.cs` 用命名互斥量 `T9Keyboard_SingleInstance_Mutex_2025` 保证单实例；主界面 `Form1` 是九宫格按键（`1`–`9`、`0`、`.`、退格、`/`、`*`、`-`、`+` 等），通过 SendInput 发送 `VK_NUMPAD1..9`（`0x61..0x69`）与 `VK_NUMPAD0`（`0x60`）。
- 另有 `Form2`（可拖动悬浮窗，`Opacity=0.4`、置顶、贴边停靠）、`Form3`/`Form4` 紧凑布局。
- 设置窗口 `help.cs` 读取 `data/t9keyboard.txt`，注册全局低级键盘钩子（`WH_KEYBOARD_LL`）：
   - 选项“NumLock 关闭状态为选字(大键盘数字)”：当 NumLock 关闭、物理小键盘发送 `Home/Up/PageUp/Left/Clear/Right/End/Down/Next` 时，改映射为数字 `7/8/9/4/5/6/1/2/3`；
  - 选项“0 键为空格”“. 键为退格”；
  - 全局热键（默认 `Ctrl + Shift + T`）用于暂停/恢复重映射；HKCU Run 开机自启（`t9keyboard`）。
- 与 `numkeyboard` 同时运行，分工是：`numkeyboard` 处理特定硬件小键盘，`t9keyboard` 处理悬浮屏幕键盘与全局 NumLock-off 改键。

### 3.2 onboard 能力核对（宿主 rootfs 实测）

- 安装：`onboard 1.4.1.1-deepin9`，主程序 `/usr/bin/onboard`（Python 入口，加载 `Onboard.OnboardGtk`），布局与资源在 `/usr/share/onboard/layouts/`。
- 系统自带布局只有：`Compact`、`Full Keyboard`、`Grid`、`Phone`、`Small`、`Whiteboard`、`Whiteboard_wide` + 配套 SVG。**没有 T9/九宫格小键盘布局**。
- `Phone` 是带西里尔/字母层的电话式布局；其数字层（`Phone.onboard:137-166`）用主键区数字 `keysym="0x31".."0x39"` / `0x30`，不是小键盘 `KP_*`。在本项目的 Rime 方案里，主键区 `1..9/0` 在无候选时被 `key_binder` 绑定为 `send_sequence "{n}{Return}"`（直接上屏数字），**不能用于 T9 编码输入**。`Compact` 也不是九宫格小键盘。因此必须提供自定义布局。
- 用户目录规则（`Onboard/Config.py:1453-1460`、`find_layout_filename` `:877-891`）：
  - 用户数据目录：`$XDG_DATA_HOME/onboard`（默认 `~/.local/share/onboard`）；
  - 用户布局目录：`$XDG_DATA_HOME/onboard/layouts/`，搜索顺序 **用户布局目录优先于** `/usr/share/onboard/layouts/`；
  - 配置来自 GSettings schema `org.onboard`（以及 `org.onboard.keyboard` 等），用户配置文件位于 `$XDG_CONFIG_HOME/onboard/` / dconf；
  - 布局选项：`org.onboard layout` 默认 `Compact`。
- 布局文件由 `.onboard`（XML）和 SVG 面板组成：`LayoutLoaderSVG.py:374-427` 解析 `<key ...>` 属性，按键几何来自 `<panel filename>` 指向的 SVG（`LayoutLoaderSVG.py:684-716`：SVG 相对 `.onboard` 所在目录 `root_layout_dir` 读取，只解析 `rect/path/g` 几何，且每个图形必须有唯一 `id`；`<include>` 才经 `Config.find_layout_filename`（`Config.py:877-891`）在用户/系统布局目录查找）。**仅有一个 `.onboard` 而没有同目录 SVG 不足以渲染出按键**。
- 内置按钮的 XML 语义（本布局顶部“设置/移动/隐藏”按钮的依据；Onboard 没有 `action`/`command` 之类的按钮属性）：
  - `layouts/key_defs.xml:187-190` 定义键模板：`quit`（`button='true'`、`label='Quit'`）、`settings`（`button='true'`、`image='preferences.svg'`）、`hide`（`button='true'`、`image='close.svg'`）、`move`（`button='true'`、`image='move.svg'`）；布局先 `<include file="key_defs.xml"/>`，再写 `<key id="settings" .../>`、`<key id="move" .../>`、`<key id="hide" .../>`，模板字段自动继承（`LayoutLoaderSVG.py:235-249、385-404`）；`move` 为 Onboard 内置移动按钮，按下并拖动可移动键盘窗口（UOS 20 真桌面已验证）。
  - `Keyboard.py:969-995` 的 `_connect_button_controllers` 按 `key.id` 绑定控制器：`BCPreferences`（`Keyboard.py:2829-2834`，`id="settings"`，释放时执行 `run_script("sokSettings")` 打开 Onboard 首选项）；`BCHide`（`Keyboard.py:2696-2706`，`id="hide"`，释放时调用 `keyboard.set_visible(False)` 隐藏屏幕键盘，进程/托盘控制保留以便再次显示）；`BCQuit`（`Keyboard.py:2842+`，`id="quit"`，退出 Onboard 进程）。`BCPreferences` 在 XEmbed/GDM/lockdown 禁用首选项时不可见（`Keyboard.py:2836-2840`）。
  - 图标文件由 `Config.get_image_filename`（`Config.py:993-1004`）先查布局目录 `images/`、再查系统 `/usr/share/onboard/layouts/images/`；Onboard 自带 `preferences.svg` 与 `close.svg` 可直接复用。
- CLI（`Onboard/Config.py` 选项定义）：
  - `onboard -l <布局名或 .onboard 路径>`（`--layout`）、`-t <主题>`、`-s <宽x高>`、`-x/-y <位置>`、`-e/--xid`（XEmbed）、`-m/--allow-multiple-instances`、`-D/--startup-delay` 等；
  - `gsettings set org.onboard layout <布局名>` 可把用户默认布局切到自定义布局；
  - 运行中通过会话总线 D-Bus 控制：服务 `org.onboard.Onboard`，对象路径 `/org/onboard/Onboard/Keyboard`，接口 `org.onboard.Onboard.Keyboard`，方法 `Show` / `Hide` / `ToggleVisible`（`Onboard/OnboardGtk.py:847-875`）。

### 3.3 Linux 首版 T9 布局设计与按键对照

- 交付物（安装器负责事务安装到用户目录；`t9-onboard` 启动前也会从已安装资源目录幂等自动部署布局到 `$XDG_DATA_HOME/onboard/layouts/`，拒绝符号链接、只写用户目录，资源缺失或失败时告警并回退）：
  - `$XDG_DATA_HOME/onboard/layouts/xiaobai-t9.onboard`（`format="3.2"`，32 个键：29 个输入/功能键（含 9 个候选键）+ 顶部 `settings`/`move`/`hide` 工具栏按钮）
  - `$XDG_DATA_HOME/onboard/layouts/xiaobai-t9.svg`（380×413，与 32 个键一一对应的 `<rect id=...>` 几何；Onboard 的 SVG 解析器只读取 `rect/path/g` 几何，不渲染 SVG 文字/图片，键面标签与图标由 `.onboard` 的 `label`/模板 `image` 决定；工具栏三键等宽）
  - 不写入 `/usr/share/onboard`，不改系统布局。
- 布局排列（与上游 `Form1.Designer.cs` 的九宫格和方向键十字区对照）：
  - 顶部工具栏（三键等宽）：`settings`（`preferences.svg` 图标，点击打开 Onboard 选项/设置）、`move`（`move.svg` 图标，Onboard 内置移动按钮，按下并拖动可移动键盘窗口）、`hide`（`close.svg` 图标，点击隐藏/关闭屏幕键盘窗口；再次显示由 Onboard 自身/控制中心/托盘控制）；
  - 候选行（工具栏下方第一行）：`1`–`9` 共 9 个等宽键（`key-cand-1`–`key-cand-9`，主键盘数字 keysym `0x31`–`0x39`，标签 `1`–`9`），用于选择输入法候选：Rime `has_menu` 时 `key_binder` 把普通数字 `1`–`9` 映射为 `KP_1`–`KP_9` 再选择候选；无候选时按 `key_binder` 的 `send_sequence "{n}{Return}"` 提交数字。候选行不参与 T9 编码输入，原有九宫格 `KP_*` 数字键保持不变；
  - 九宫格：第一行 `7 8 9`、第二行 `4 5 6`、第三行 `1 2 3`，第四行 `0` 横跨三列（`7` 键副标签保留 `，。？！`）；
  - 左列：中文标点 `， 。 ？ ！`（`char` 直出）；右列：退格（`⌫ 退格`，`KP_Decimal`）、方向键十字区 `← ↑ →` / `↓`、确认（`↵ 确认`，`KP_Enter`）；
  - 方向键修正为上游十字布局且语义未反转：`←`（`KP_Divide`）→ Rime `Page_Up`（上页）、`→`（`KP_Multiply`）→ `Page_Down`（下页）、`↑`（`KP_Subtract`）→ `Up`（上选）、`↓`（`KP_Add`）→ `Down`（下选）；键面只显示箭头，tooltip 标明“上页/上选/下页/下选（KP_*）”。上游 `Form1.cs:433-493` 中 `/ * - +` 左键为方向键、右键才发送运算符；Linux 版 Onboard 单键不区分左右键，统一发送对应 `KP_*`，在 Rime `has_menu` 时由 `key_binder`（`scheme/xiaobai_simp.schema.yaml:314-317`）转为翻页/翻选。
- 启动与选择：
  - 首选启动：`t9-onboard --layout xiaobai-t9 --size 380x413`（包装器先自动部署用户布局/在 fcitx4 下部署随包 Rime Lua 运行库，再定位系统 `onboard` 并保留参数；无包装器时等价于 `onboard --layout xiaobai-t9 --size 380x413`；`-l` 同时接受布局名与文件路径；实现时会把上述用户目录加入检测，见 8.2 的适配项）；
  - 设为默认：`gsettings set org.onboard layout xiaobai-t9`（只写入用户设置；控制中心提供“启动屏幕键盘（Onboard）”与“设为默认 Onboard 布局”，不静默改宿主配置）；
  - 显示/隐藏/切换其他布局：D-Bus `org.onboard.Onboard` `/org/onboard/Onboard/Keyboard` 的 `Show`/`Hide`/`ToggleVisible` 与 Onboard 自身界面/托盘；控制中心内置托盘（与 `t9-settings` 同进程，不新增第三程序）经 `OnboardAdapter` 调用这组 D-Bus 方法提供显示/隐藏/切换，控制中心状态页提供启动与设为默认布局（见 8.2 第 6 条）。
- 按键对照（全部使用小键盘 keysym，使 Rime `key_binder` 生效；上游实现与 Rime 依据均已在源码中核对）：

| 屏幕键（位置/标签） | 上游 t9keyboard 行为 | Linux onboard 键（keysym） | Rime `xiaobai_simp.schema.yaml` 依据/语义 |
| --- | --- | --- | --- |
| 候选行 `1`–`9`（工具栏下第一行） | 上游无对应（Linux 新增，用主键盘数字选择候选） | 主键盘数字 `0x31`–`0x39`（`key-cand-1`–`key-cand-9`，标签 `1`–`9`） | `key_binder`: 普通数字 `1`–`9` 在 `has_menu` 时映射为 `KP_1`–`KP_9`（`:293-302`）选择候选；无候选时 `send_sequence "{n}{Return}"` 提交数字（`:304-313`）。与九宫格 `KP_*` 键共存 |
| 数字 `1`–`9`（九宫格 789/456/123） | 发送 `VK_NUMPAD1..9` | `KP_1`–`KP_9`（`0xffb1`–`0xffb9`） | `key_binder`: `KP_1..KP_9 → 1..9 when always`（`:280-288`） |
| 数字 `7` | 标点/分隔（由 Rime 处理） | `KP_7`，副标签 `，。？！` | speller `delimiter: "7"`、`punctuator` 预设、T9 编码规则（由 rime-scheme 负载负责） |
| `0`（第四行横跨三列） | 发送 `VK_NUMPAD0`（长按语音在上游是附加功能） | `KP_0`（`0xffb0`），标签 `0 空格` | `key_binder`: `KP_0 → space when has_menu`（`:279`） |
| `←`（右列左，`KP_Divide`） | `chu` `/` 左键 `←`，右键 `/` | `KP_Divide`（`0xffaf`） | `KP_Divide → Page_Up when has_menu`（`:314`，上页/上一页） |
| `→`（右列右，`KP_Multiply`） | `cheng` `*` 左键 `→`，右键 `*` | `KP_Multiply`（`0xffaa`） | `KP_Multiply → Page_Down when has_menu`（`:315`，下页/下一页） |
| `↑`（十字上，`KP_Subtract`） | `jian` `-` 左键 `↑`，右键 `-` | `KP_Subtract`（`0xffad`） | `KP_Subtract → Up when has_menu`（`:316`，上选/上一候选） |
| `↓`（十字下，`KP_Add`） | `jia` `+` 左键 `↓`，右键 `+` | `KP_Add`（`0xffab`） | `KP_Add → Down when has_menu`（`:317`，下选/下一候选） |
| `⌫ 退格` | `.` 键退格（上游设置项可改） | `KP_Decimal`（`0xffae`） | `KP_Decimal → BackSpace when composing/has_menu`（`:321-322`） |
| `↵ 确认` | 确认/上屏（`SendKeys.Send("{enter}")`） | `KP_Enter`（`0xff8d`） | `KP_Enter → Return when has_menu`（`:323`） |
| `， 。 ？ ！`（左列） | 左键直接上屏中文标点（右键 ASCII） | 4 个 `char` 字符键（`，` U+FF0C、`。` U+3002、`？` U+FF1F、`！` U+FF01） | 直接字符输入，不经 `key_binder` |
| `设置`（顶部左，`settings`） | 上游无对应（Linux 新增） | Onboard 内置 `settings` 按钮（`key_defs.xml:188`，`preferences.svg`） | `BCPreferences` → `run_script("sokSettings")` 打开 Onboard 选项/首选项 |
| `隐藏`（顶部右，`hide`） | 上游无对应（Linux 新增） | Onboard 内置 `hide` 按钮（`key_defs.xml:189`，`close.svg`） | `BCHide` → `keyboard.set_visible(False)` 隐藏屏幕键盘窗口（不退出进程，可由控制中心/托盘再次显示） |
| `移动`（顶部中，`move`） | 上游无对应（Linux 新增） | Onboard 内置 `move` 按钮（`key_defs.xml:190`，`move.svg`） | 拖动移动键盘窗口（UOS 20 真桌面验证：窗口从 (455,570) 移至 (535,620)） |

- 不在首版 T9 布局中伪造的按键：语音键（依赖 `t9s2t`）、鼠标键、长按 0 语音、字母层等。
- 明确的移植缺口（首版不做，需如实告知用户）：
   1. **物理小键盘 NumLock 关闭时的改键**（上游用 `WH_KEYBOARD_LL` 把 `KP_Home/KP_Up/...` 改成数字）：本项目不采用系统级键盘拦截、钩子、设备读取或改键工具（不使用 WH_KEYBOARD_LL 等价机制、evdev/uinput、keyd/kanata/interception、udev hwdb、setxkbmap/xmodmap 等）；首版要求物理小键盘在 NumLock 开启状态使用，由 Rime `key_binder` 映射 `KP_*`。
  2. 悬浮窗拖动/透明度/贴边停靠（onboard 自身窗口行为），长按 `0` 触发语音，开机自启（上游写 HKCU Run；Linux 首版由用户手动从控制中心启动，不擅自写桌面自启项）。
  3. 上游 `Form1` 对 `+ - * /` 的“左键方向键/右键运算符”双语义在 Onboard 单键布局中只保留方向键对应的 `KP_*`（由 Rime 转为翻页/翻选）；`Ctrl`/鼠标/字母层等其余行为不逐一复制。
- 已验证：`tst_onboard_layout` 结构测试（1160 checks，解析 XML/核对 32 键/候选行 keysym 与位于原键行之上/布局顺序/方向键十字与顺序防反转/SVG 一一对应，见 `docs/verification.md` §3.6）；隔离 XDG 下用 Onboard 自身 `LayoutLoaderSVG` 加载得到 32 个键且 32 个 SVG 几何全部匹配，`settings`/`move`/`hide` 为 `BUTTON_TYPE` 并解析到 `preferences.svg`/`move.svg`/`close.svg`；t10 在 UOS 20 真桌面以全新 `XDG_DATA_HOME` 运行 `t9-onboard --layout xiaobai-t9`，日志确认自动部署并加载用户目录布局，拖动 `move` 按钮窗口从 (455,570) 移至 (535,620)（截图 `.tmp/t10-{before,after,verified}.png`、日志 `.tmp/uos-transfer/t10-onboard3.log`、`tst_onboard_wrapper` 264 checks）。
- 未验证项：Onboard 其余按键在真实桌面会话的点击输入、真实输入焦点下的候选交互、`gsettings` 默认布局持久化与不同 Onboard 版本兼容性；隔离加载不创建窗口。

## 4. numkeyboard → Rime / fcitx5 按键与 onboard 适配

### 4.1 上游事实

- `output/numkeyboard/numkeyboard/Form1.cs`（约 787 行，manifest 要求管理员权限）：
  - 通过 WMI `Win32_PnPEntity` 探测特定 USB 键盘 `VID_32C2` / `PID_0012`；
  - 安装 `WH_KEYBOARD_LL` 全局钩子，按 `data/numkeyboard.txt` 改写按键；
  - 界面可配置键位：`BrowserHomeKey`、`TabKey`、`LaunchMailKey`、`LaunchApp2Key`（四个功能键）、`Ctrl`（`comboBoxCtrl`）、`Single0Key`/`Triple0Key`（0 键单击/三击）、`DotKey`（`.` 键）；
  - 动作枚举包含：无、Ctrl、Shift、语音输入（发送 `Ctrl+Alt+D`，并在需要时自动启动 `t9s2t`）、ESC、退格、空格、逗号、句号、Tab、`0`、`.`、Ctrl+A/C/V/X/Z、Ctrl+Shift、Alt+A、鼠标键开关等；三击 0 的判定窗口约 200 ms；还有强制断开模式 `Ctrl+Alt+Shift+V`；HKCU Run 自启动。
- 上述功能强依赖 Windows 驱动/钩子/特定硬件；Linux 没有同款设备映射前提。

### 4.2 Linux 映射

| numkeyboard 能力 | Linux 首版处理 |
| --- | --- |
| 小键盘数字/`0`/`.`/翻页/翻选/确认 输入 | **由 Rime 方案原生 `key_binder` 完成**（见 3.3 表）：NumLock 开启时物理小键盘发送 `KP_*`，与 onboard 自定义布局发送同一组 keysym；无需改键程序 |
| fcitx 切换/触发键 | 由 fcitx5 自身配置（`profile` 的触发键 / `fcitx5-configtool`）管理；控制中心只读展示当前输入法组/状态并提供 `fcitx5-remote` 操作（如切换输入法、重载），**不写 Windows 风格热键** |
| 四个功能键（BrowserHome/Tab/Mail/App2）重映射 | **首版不做**：需要系统级键盘拦截/设备级重映射，违反本项目安全合规硬约束（禁止 evdev/keyd/udev 等）；不改写硬件按键事件 |
| 0 键单击/三击判定、`. `键重映射 | **首版不做**（三击/长按计时属硬件钩子逻辑）；onboard 屏幕布局把 `0` 与 `.` 直接映射为 `KP_0`/`KP_Decimal` |
| 语音输入键（Ctrl+Alt+D → t9s2t） | **首版范围外**（t9s2t 不迁移） |
| 提权、开机自启、特定 VID/PID 设备检测 | **首版不做**，不写宿主规则/服务 |

- 结论：`numkeyboard` 在 Linux 首版没有独立 GUI 设置页；其“让九宫格小键盘可输入 T9 编码”的核心目的已由 **Rime key_binder + onboard T9 布局** 覆盖；控制中心只呈现“按键适配说明 + 启动 t9-onboard（系统 onboard）+ fcitx5 状态/切换 + 内置托盘显隐控制”作为可执行入口。避免做出点击无效果的“硬件改键”假设置。

## 5. t9configui → 控制中心 GUI

### 5.1 上游实现方式总览

`output/t9configui/t9configui/Form1.cs` 直接编辑 Windows 安装目录/用户目录中的文件与注册表：

- 直接改 `data/xiaobai_simp.schema.yaml`（`spelling_hints`、`delimiter`、`algebra` 模糊音/多一码、`key_binder` 的 `Left/Right`、`custom_phrase.enable_completion`）；
- 直接改 `data/xiaobai.dict.yaml`（`#- dicts/ywz` 颜文字词库开关）；
- 改写 `%APPDATA%\Rime\weasel.custom.yaml`、`%APPDATA%\Rime\default.custom.yaml`、`%APPDATA%\Rime\weasel.yaml`，以及注册表 `HKCU\Software\Rime\Weasel\PreeditCode`；
- 写 `%APPDATA%\Rime\bmzs.txt`（内容 `1`=数字编码展示，`0`=拼音）；
- 每次修改后调用 `DeployNow()`（`WeaselDeployer /deploy` + 重启 `WeaselServer`）。

**Linux 统一原则**：绝不修改共享 `/usr/share/rime-data/default.yaml` 或交付方案文件（`scheme/`）中的基准 schema；方案级设置写入用户 Rime 目录的 `xiaobai_simp.custom.yaml` 的 `patch:`，全局设置写入 `default.custom.yaml` 的 `patch:`；外观由 fcitx5 classicui 自行管理。写入后调用 Rime 用户部署（`rime_deployer --build <user_dir> <shared_dir>`，复用 `linux/include/t9linux/rime_deployer.h`），并按需重载 fcitx5。

### 5.2 逐项映射与首版取舍

> **t4 集成更新（2026-12-22）**：下表协议由 rime-scheme 定稿并通过隔离部署与 keysym 探针验证（`docs/rime-audit.md` §5.7、§7.4）；控制中心 T9 设置页（`linux/settings/src/t9_settings_page.cpp`，`tst_t9_settings_page` 464 checks）已实现全部受管键的双向映射、应用/恢复默认事务与离线只读，测试覆盖 19 条模糊音默认值与逐项切换、page_size 1–9 边界、分隔符/方向/多一码、部署重载与失败展示。下表结论中“已实现”同时覆盖方案侧与控制中心。

| 上游设置项 | 上游写入/键（证据） | Linux 等价实现与路径（受管键协议见 rime-audit §5.7） | 首版结论 |
| --- | --- | --- | --- |
| 选词记忆（“记住打过的词并参与组句”） | `xiaobai_simp.custom.yaml` 内 `"xiaobai/learning": false`（关时写入；默认无此键=开）。`Form1.cs:437-493`；`xiaobai_learning.lua:90` 读取 | 用户 Rime 目录 `xiaobai_simp.custom.yaml` 的 `patch: xiaobai/learning: true / false`（显式写当前值，默认 `true`）；由 `xiaobai_learning.lua` 读取（`~= false` 开启） | **已实现**（保留用户其他 patch 键，见 8.2） |
| 短语组合（`〔短语组合〕` 候选） | 上游 `t9configui` 未单独暴露，仅与选词记忆共用复选框；但 `xiaobai_learning.lua:177` 原生读取 `xiaobai/combine`（`false` 关闭） | `xiaobai_simp.custom.yaml`: `xiaobai/combine: true / false`（默认 `true`）；显式写当前值 | **已实现**（rime-scheme 已确认该键为原生支持项；控制中心与“选词记忆”分开展示） |
| 编码提示（`spelling_hints` 99/0） | 正则改 schema 的 `  spelling_hints: 99`↔`0`（`Form1.cs:952-973`） | `xiaobai_simp.custom.yaml`: `translator/spelling_hints: 99` 或 `0`（默认 `99`）；已用探针验证 `0` 时候选编码注释为空 | **已实现** |
| 编码展示：数字 / 拼音 | 写 `<Rime 用户目录>/bmzs.txt` 为 `"1"` / `"0"`（`Form1.cs:2311`；`t9_code_comment.lua:19-21` 目前读 `%APPDATA%\Rime\bmzs.txt`） | 写 `$rime_user_dir/bmzs.txt`（`1` 数字/`0` 拼音）；**依赖 rime-scheme 把 `t9_code_comment.lua` 的路径改成 `rime_api.get_user_data_dir()`** | **已实现**（`t9_code_comment.lua` 路径已在 `scheme/` 修复并验证） |
| 候选数量（`menu/page_size`，默认 9） | 先清空再重写 `default.custom.yaml`，写入 `menu/page_size` 与 `schema_list`（`Form1.cs:1029-1053`；会覆盖用户其它配置） | 用 `RimeCustomPatch::merge` 只改 `default.custom.yaml` 的 `patch` 中 `menu/page_size`，保留用户已有项，不覆盖 `schema_list`；校验为正整数 1–9（默认 9） | **已实现**（复用 `rime_patch.h`；优于上游的整文件重写） |
| 超四字联想（`custom_phrase` 补全） | 改 schema `custom_phrase.enable_completion: false`↔`true`（`Form1.cs:2229-2260`） | `xiaobai_simp.custom.yaml`: `custom_phrase/enable_completion: true / false`（默认 `false`）；均为标量键，无列表顺序冲突 | **已实现** |
| 联想提示（predictor） | `xiaobai_simp.custom.yaml` 插入 `"engine/processors/@before 0": predictor`、`"engine/translators/@before 0": predict_translator`、`predictor: {db: predict.db, max_candidates: 5, max_iterations: 0}`；没有 `predict.db` 时复选框禁用（`Form1.cs:518-583`） | 宿主 rootfs 未发现 Rime predict 插件（无 `predictor`/`predict_translator` 符号及 `librime-plugin-predict`），也无可用的 `predict.db` 数据资产 | **首版范围外**：控制中心不显示可点击的联想提示开关；仅在无能力时说明原因，绝不伪造/不写无效 patch |
| 模糊音（19 组，双向/单向） | 取消/注释 schema `speller/algebra` 中对应 `derive/...` 行（`Form1.cs:118-136` 与 `button7`–`button50`） | `xiaobai_simp.custom.yaml`: `speller/algebra` **整表替换**为 68 条基础规则 + 已开启的 `derive` 行（位于 `erase/^;.*$/` 后、首个 `xform/^a/8/` 前，顺序固定）；19 组规则/标签/按钮对照见 rime-audit §5.7.3。注意上游“hua => fa”标签实际规则是 `derive/^f([ao])/hu$1/`（fa => hua） | **已实现**：单组 `n=>l`、19 组全开均部署成功且探针验证；控制中心 19 组逐项开关与默认值由 `tst_t9_settings_page` 覆盖 |
| 7 键功能（分隔/筛选） | 改 schema `delimiter: "7"` 与注释 `#- xform/;/7/`、`#- xform/^;/7/`（`Form1.cs:1950-2010`） | 分隔：`speller/delimiter: "7"` + algebra 不含两条 `xform`；筛选：`speller/delimiter: ""` + algebra 在首个 `xform` 段末插 `xform/^;/7/`、末尾插 `xform/;/7/`（同为整表替换，见 rime-audit §5.7.2–5.7.3） | **已实现**：分隔 `1867`→preedit `186'`；筛选 `1867` 不再分隔、`18678`/`18678888` 可筛选；控制中心提供分隔/筛选切换 |
| 多一码候选（单字母编码） | 取消/注释 schema `speller/algebra` 的 `derive/^([a-z]{1})([a-z])$/$1/`（`Form1.cs:2163-2224`） | 同一 `speller/algebra` 整表：开启时在 `erase/^;.*$/` 后插 `derive/^([a-z]{1})([a-z])$/$1/`（位于模糊音规则前；默认关） | **已实现**：输入 `6` 由基线 啊/哦/噢/呵/喔 变为 你/沒/那/呢/嗎；控制中心提供开关 |
| 方向键功能（翻页/控制光标） | 正则改 schema `key_binder` 的 `Left/Right` 绑定（`Form1.cs:2031-2056`） | `xiaobai_simp.custom.yaml`: `key_binder/bindings` **整表替换**为 schema 的 38 条有效绑定，仅 `Left`/`Right` 两条的 `send` 在 `Left/Right`（默认，控制光标）与 `Page_Up/Page_Down`（翻页）之间切换；必须渲染为 YAML 映射（加引号的字符串会让全部绑定失效），见 rime-audit §5.7.4 | **已实现**：`64+Left`（光标）与 `64+Right`（翻页 `pageno=1`）均探针验证；控制中心提供光标/翻页切换 |
| 颜文字（`dicts/ywz`） | 改 `xiaobai.dict.yaml` 中 `#- dicts/ywz` ↔ `- dicts/ywz`（`Form1.cs:2071-2115`） | 不编辑主词典、不并入 `import_tables`：`scheme/dicts/ywz.dict.yaml` 随负载分发（644 行、628 条 `7+拼音` 码、8 分类），新增 `scheme/lua/xiaobai_kaomoji.lua`；用户补丁 `xiaobai_simp.custom.yaml`: `xiaobai/kaomoji: true / false`（默认 `false`），`7+分类拼音` 码（如 `71496414`）生成 `[生气]` 候选 | **已实现**：`71496414` 出 5 个生气类颜文字，默认关不影响普通输入；控制中心提供开关 |
| emoji 开关 | 读 `data/xiaobai_simp.custom.yaml`，替换 `#simplifier@emoji_suggestion` ↔ `simplifier@emoji_suggestion`（`Form1.cs:2117-2161`） | 当前 schema 不存在 `simplifier@emoji_suggestion`，emoji 由 `lua_translator@*xiaobai_emoji` 提供。Linux 在 `xiaobai_emoji.lua` 增加 `xiaobai/emoji` 开关（未设置/`~= false`=开，默认开）；关写 `xiaobai_simp.custom.yaml`: `xiaobai/emoji: false`，不写 `simplifier@emoji_suggestion` | **已实现**：默认 `7426` 出 🔥；`xiaobai/emoji: false` 时无 emoji；控制中心提供开关 |
| 输入码提示（“数字换成拼音”，`preedit_type: code`） | 写注册表 `HKCU\Software\Rime\Weasel\PreeditCode` 并同步 `weasel.yaml` 的 `preedit_type`（`Form1.cs:191-260`） | Linux 没有 Weasel 注册表与 `weasel.yaml`；应用内 preedit 由 fcitx5-rime 的 `PreeditMode`（`conf/rime.conf`）与 fcitx5 classicui 控制 | **首版不直接改写**：控制中心显示说明并引导用 `fcitx5-configtool` 调整 fcitx5-rime；不猜测枚举值写配置、不写无效 patch |
| 候选大小（`font_point`，默认 14） | 改 `weasel.yaml` 的 `font_point`（`Form1.cs:1930-1945`） | fcitx5 classicui 全局配置 `$XDG_CONFIG_HOME/fcitx5/conf/classicui.conf` 的 `Font`（例如 `Font="Sans 14"`），对所有输入法生效 | **首版不直接改写**：说明并引导用 `fcitx5-configtool`（或后续版本提供独立外观页） |
| 候选方向（横排/竖排） | 改 `%APPDATA%\Rime\weasel.custom.yaml` 的 `"style/horizontal"`（`Form1.cs:978-1002`） | fcitx5 classicui 全局配置 `classicui.conf` 的 `Vertical Candidate List=True/False` | **首版不直接改写**：说明并引导用 `fcitx5-configtool`；不写无效 patch（`style/horizontal` 仅 Weasel 读取） |
| 初始化（恢复外观默认） | 重写 `weasel.custom.yaml` 为 `style/color_scheme: dota_2`、`style/horizontal: false`（`Form1.cs:1004-1020`） | Linux 没有 Weasel 主题；映射为控制中心“恢复 T9 默认设置”：仅移除/回退本工具写入的全部受管键（见 rime-audit §5.7.1：`xiaobai/learning`、`xiaobai/combine`、`translator/spelling_hints`、`custom_phrase/enable_completion`、`xiaobai/emoji`、`xiaobai/kaomoji`、`speller/algebra`、`speller/delimiter`、`key_binder/bindings`、`menu/page_size`、`bmzs.txt`），保留 `simplifier/opencc_config` 与用户其他键，不动 fcitx5 全局主题 | **已实现**：恢复 T9 默认仅移除/回退全部受管键（`tst_t9_settings_page` 覆盖） |

### 5.3 控制中心能力（现状）

控制中心位于 `linux/settings/`（`t9-settings`，DTK/Qt/C++，链接公共核心库），由主窗口外壳注册 5 个页面并内置托盘（详见 `docs/control-center.md`）：

1. **状态概览**：展示运行环境（系统、内核、输入法框架、运行状态、当前输入法/当前 Rime 方案）、用户 Rime 目录、librime 与插件/共享数据、Onboard 与用户布局（检测 `xiaobai-t9`）、T9 方案启用状态；操作按钮为“打开部署安装器”“启用 T9 方案”“重新部署 Rime”“重载 fcitx”“启动屏幕键盘（Onboard）”“启动 fcitx”“切换到 T9（rime）输入法”“设为默认 Onboard 布局”“刷新状态”。所有写操作与外部命令仅在非离线模式且框架受支持时启用；探测/重载经 `FcitxController`（fcitx5 实测，fcitx4 在 UOS 20 原机 172.16.83.128 验证真实运行状态/重载与 status0 夹具），切换输入法经 `fcitx5-remote`/`fcitx-remote -s rime`（不注入按键），Onboard 默认布局经用户级 `gsettings set org.onboard layout xiaobai-t9`，“打开部署安装器”启动同目录 `t9-installer`；
2. **T9 设置**：已实现全部受管键的读取/写入与双向映射：`xiaobai_simp.custom.yaml` 的选词记忆、短语组合、编码提示（99/0）、超四字联想、emoji、颜文字、19 组模糊音（逐项）、7 键分隔/筛选、方向键光标/翻页、多一码、`speller/algebra` 与 `key_binder/bindings` 整表替换；`default.custom.yaml` 的候选数量（`menu/page_size` 1–9，默认 9）；以及 `bmzs.txt` 数字/拼音编码展示。合并保留用户已有其他 patch 键，应用前校验，应用后事务化写入并部署 Rime、在运行中时重载 fcitx，提交后失败保留已保存文件并提示「已保存/未生效，可重试或手动重启 fcitx」；支持“恢复默认”（仅回退受管键，保留 `simplifier/opencc_config` 等）与“重新读取”；离线只读禁用写入。联想提示（predictor）、输入码提示、候选大小、候选方向在 Linux 无对应能力，只做说明（不写无效 patch）；语音为范围外；
3. **皮肤**：管理 fcitx5 classicui 用户级主题（内置 4 个预设：清朗·浅色/清朗·深色/高对比·浅色/高对比·深色，另发现系统只读主题如 deepin-dark），支持应用、创建副本、删除、导出/导入 `.t9skin`、保存编辑、离线预览、事务回滚与外部变更检测；8 组图片支持生成/选择 PNG/重置；同时提供用户级 Onboard 背景图设置，写入 `$XDG_CONFIG_HOME/t9linux/onboard-background.png`（≤2 MiB、单边 ≤4096 像素、仅常规文件不跟随符号链接），仅对经 `t9-onboard` 启动的 Onboard 生效。仅写用户 XDG，`classicui.conf` 按键级补丁保留其他键与注释；详见 `docs/control-center.md` 与 `docs/skin-audit.md`；
4. **诊断与修复**：实现 helpme 映射（见第 6 节）的只读诊断与 7 个修复动作（打开部署安装器、重新部署 Rime、重载 fcitx、启动 fcitx、切换到 rime 输入法、启动屏幕键盘、部署随包 Rime Lua 运行库）；离线只读 21 项，在线且识别到受支持框架时追加当前输入法与当前 Rime 方案两项共 23 项；每条诊断展示分组/级别/标题/详情，修复动作二次确认并展示结果；
5. **关于**：版本、应用身份（appid）、Qt/DTK 版本、数据路径与安全边界说明；
6. **内置托盘**：与 `t9-settings` 同进程的 StatusNotifierItem（SNI）+ DBusMenu 托盘，不新增第三程序；菜单提供打开控制中心、启动/显示、隐藏、切换 Onboard 与退出；无会话总线/无 Watcher/无宿主时静默降级，状态可由 `status()` 读取；只调用 `OnboardAdapter`（D-Bus `Show`/`Hide`/`ToggleVisible`、启动），不监听、不合成键盘事件。

详细使用、测试与隔离方法见 `docs/control-center.md`。所有用户级补丁合并而非覆盖已有 `custom.yaml`；实现基于公共核心库的 `RimeCustomPatch`/`OnboardAdapter`/`FcitxController`/`Transaction` 接口；皮肤基于 `SkinStore`/`SkinTheme`/`SkinImage`/`SkinIni`，背景基于 `OnboardBackground`。

## 6. helpme → 诊断与修复（控制中心面板）

### 6.1 上游事实

`output/helpme/helpme/Form1.cs`（约 619 行）是 WinForms 新手导览：

1. 若 `t9s2t\t9s2t.exe` 未运行则最小化启动，若 `numkeyboard.exe` 未运行则启动，等待 900 ms；
2. 用置顶箭头窗 + `WH_MOUSE_LL` 全局鼠标钩子绘制引导覆盖层；
3. 用 `keybd_event` 发送 `Win+Space` 切换输入法，15 秒超时；
4. 确保 WeaselServer 运行，强制打开 NumLock、关闭 CapsLock；
5. 用 `ImmGetConversionStatus` 检查中文模式，不在中文模式则发 Shift；
6. 通过 `VK_NUMPAD6/4/4/8/6` 模拟键入 `64486` 作为自测；
7. 退出时释放 Win 键，防止卡键。

### 6.2 Linux 映射

| helpme 步骤 | Linux 首版对应动作 | 说明 |
| --- | --- | --- |
| 启动语音/硬件小键盘 | 不适用（t9s2t/numkeyboard 首版不在） | 不拉起不存在的程序 |
| 引导覆盖层/鼠标钩子 | 不迁移 | Linux 桌面环境差异大，无跨桌面覆盖层方案 |
| Win+Space 切输入法 | 调用 `fcitx5-remote -s <im>` / `fcitx5-remote --check` / `fcitx5-remote -n`（fcitx4 经 `fcitx-remote` 适配，UOS 20 原机验证运行状态/重载与 status0 夹具；真实切换/输入未验收） | 实测与适配语义：fcitx4 `fcitx-remote` 退出 0 且 stdout `0`/`1`/`2` 均判守护进程运行中（`0`=未激活/关闭，非未运行），仅非 0 退出码判未运行，退出 0 但空/未知输出报无法确认（§16.1、§16.3）。`fcitx5-remote --check` 在会话总线不可达时退出 1；总线可连但未检测到 fcitx5 进程时曾观察到退出 0 并输出 `1`（状态码），因此仅凭退出码不能判为运行中。代码判定：非 0 退出不运行；退出 0 时输出 `0`/`2` 需会话总线可连或匹配的 fcitx5 进程之一，空输出需两者之一，输出 `1` 需两者同时成立，其他输出或证据不足不判运行中并给出原因。`-n` 输出当前输入法名；`-r` 重载配置（仅在二次确认运行中后调用）；`-s <im>` 切换输入法。验证时宿主 fcitx5 未运行，真实重载/切换效果未实测 |
| 确保输入法中文模式/方案 | 查询 fcitx5-rime D-Bus `/rime` 接口 `org.fcitx.Fcitx.Rime1`：`GetCurrentSchema`、`ListAllSchemas`、`SetSchema`、`IsAsciiMode`、`SetAsciiMode` | 本环境只读内省已验证接口与方法签名；只读查询不改变宿主 |
| 部署/修复 Rime | `rime_deployer --build <rime_user_dir> <rime_shared_data_dir>`；必要时 `fcitx5-remote -r` 或重启 fcitx5（用户确认后） | 复用核心库 `rime_deployer.h`/`fcitx_controller.h`；不修改 `/usr/share/rime-data` |
| 模拟输入 `64486` 自测 | 控制中心提供可聚焦输入框与操作说明，由用户在真实输入焦点下通过物理/onboard 小键盘手动输入自测；**不进行任何系统级键盘模拟或注入**（不使用 xdotool/ydotool/wtype/XTest 等） | 不伪造系统级键盘模拟；不依赖特定 Windows 键盘布局 |

- 首版诊断项清单（与部署工具一致，全部只读探测后给出中文状态与修复入口）：
  1. 运行环境：Qt/DTK 版本、会话类型（X11/Wayland）、fcitx5/fcitx4 是否安装与运行、是否存在 Rime 插件（fcitx5：`/usr/share/fcitx5/addon/rime.conf` 与 `inputmethod/rime.conf`；fcitx4 路径已在 UOS 20 实机验证只读探测）；
  2. Rime 数据：用户目录是否存在/可写（fcitx5：`$XDG_DATA_HOME/fcitx5/rime`；fcitx4：`$XDG_CONFIG_HOME/fcitx/rime`）、共享数据目录是否存在（`/usr/share/rime-data`）、`rime_deployer` 是否可执行、Lua 插件是否可用（fcitx4 下检查系统插件或随包 Rime Lua 运行库的有效性/用户目录部署状态）；
  3. 方案状态：`xiaobai_simp` 是否在用户补丁的 `schema_list` 中、`default.custom.yaml`/`xiaobai_simp.custom.yaml` 是否合法、`bmzs.txt` 当前值、当前 fcitx5 输入法/方案；
  4. Onboard：可执行文件、系统布局列表、自定义 `xiaobai-t9` 布局文件是否齐全、onboard 是否运行（D-Bus `org.onboard.Onboard`）；
  5. 修复操作（7 个）：打开部署安装器、启用方案（合并 `default.custom.yaml`）、部署 Rime、重载/启动 fcitx5、启动/显示 onboard、切换到 rime 输入法、部署随包 Rime Lua 运行库（仅 fcitx4）；每个操作显示命令/结果，失败给出原因，不静默修改宿主。

> 诊断项数量随探测模式变化：离线只读（`--offline`/`--screenshot` 或探针关闭）为 21 项（含 `fcitx-running`/`onboard-running` 的离线降级说明）；在线且识别到受支持框架时追加 `input-method`（当前输入法，fcitx5 为 `fcitx5-remote -n`；fcitx4 的 `fcitx-remote` 不支持 `-n`，按设计跳过）与 `current-schema`（当前 Rime 方案，fcitx5 经只读 D-Bus，fcitx4 仅提示未实现）共 23 项；输入法未运行时这两项标注跳过查询。fcitx4 下 `rime-lua` 行在随包 Rime Lua 运行库已部署/可用时分别给出通过说明，并带 7 个修复动作中的“部署 Rime Lua 运行库”（`install-rime-runtime`）。`tst_settings_core` 单元测试覆盖离线 21 项与在线（运行中/未运行）23 项的计数、追加项与跳过分支；`tst_installer_core`/`tst_installer_offscreen` 覆盖新增动作与诊断行；交付截图为离线 21 项。

## 7. t9s2t、ceui、t9skin 与其他边界

### 7.1 t9s2t（语音识别）——首版范围外

- 事实：`.NET Framework 4.8` WinForms 托盘程序，依赖 `NAudio 2.3.0`、`Newtonsoft.Json`、`sherpa-onnx 1.13.3 win-x64`；从 `https://t9.xiaobai.pro/models/models.json` / `engine.json` 下载模型与引擎（镜像 `https://wp.xiaobai.pro:1111/d/...`，`.tar.bz2`）；热键 `Ctrl+Alt+D` 按住说话，`WaveInEvent` 录音 + VAD，支持 SenseVoice/Paraformer/ParaformerLarge/ParaformerStreaming/OfflineZipformer(X-ASR)，结果通过剪贴板 + `SendKeys "^v"` 注入；单实例互斥量 `Global\t9s2t_single_instance_mutex_v3`，写 HKCU Run 自启。
- 结论：Linux 首版**不迁移**语音识别。原因：Windows 专属录音/键盘注入链路 + 需下载大型模型与 onnxruntime 资产 + 网络服务/许可未审计。首版不放置“语音输入”按钮或占位开关；在控制中心说明页与文档中列为后续范围。若后续实现，应作为独立组件评估 whisper.cpp / sherpa-onnx Linux 与 fcitx5 输入上下文提交，不混入首版。

### 7.2 ceui（候选界面）——不迁移

- 事实：`output/ceui/ceui/ceui.cpp` 仅 36 行，调用 `GetKeyboardLayoutList` + `ImmGetIMEFileName`/`ImmGetDescription` 枚举 Windows 键盘布局与输入法；README 中“候选词弹窗”与实际源码不符，仓库中没有候选窗实现。
- 结论：Linux 候选界面由 fcitx5 classicui + Rime 提供，首版不实现自绘候选窗/弹窗；候选外观由控制中心皮肤页管理 fcitx5 classicui 主题（见 §7.3）。上游 README 的“ceui=候选界面”描述按源码事实纠正记录。

### 7.3 t9skin（Weasel 皮肤）——由控制中心皮肤页替代

- 事实：WinForms 皮肤编辑器，面向 Weasel 的 `weasel.yaml`/`weasel.custom.yaml`；按行字符串替换编辑 `xiaobai` 主题的 **13 个颜色槽 + 3 个阴影项**（旧文写的“14 个颜色槽”经源码复核更正），保存后调用 `WeaselDeployer /deploy`；依赖 Cyotek ColorPicker、含过时的 Avalonia 引用。只读审计与逐项证据见 [`docs/skin-audit.md`](skin-audit.md) §5–§6。
- 结论：Linux 没有 Weasel，不迁移皮肤编辑器与 `weasel.yaml` 键名；候选外观由 fcitx5 classicui 主题管理，控制中心皮肤页已按 [`docs/skin-audit.md`](skin-audit.md) 的模型实现用户级主题的发现/应用/副本/删除/重置/保存编辑/离线预览/`.t9skin` 导入导出与冲突确认，只写用户 XDG 并保留既有配置；软键盘（Onboard）背景图由同页独立设置到 `$XDG_CONFIG_HOME/t9linux/onboard-background.png`（仅对经 T9 入口 `t9-onboard` 启动的 Onboard 生效）。真实 fcitx5 重载、主题渲染与 Onboard 背景显示未实机验收，限制见 [`docs/control-center.md`](control-center.md) 与 `docs/skin-audit.md` §10。

### 7.4 Rime Lua 扩展与词典（属于 `scheme/` 方案文件，由 rime-scheme 负责，非独立 GUI 工具）

- 已审计：`t9_code_comment.lua`（读取 `bmzs.txt`，当前硬编码 `%APPDATA%\Rime`，**必须改为 `rime_api.get_user_data_dir()`**）、`xiaobai_learning.lua`（已用 `rime_api.get_user_data_dir() .. '/xiaobai_learned.tsv'`）、`xiaobai_emoji.lua`（T9 emoji 转换）、`t9_preedit.lua`（当前 schema 注释未启用）、`output/rime.lua`（日期/时间等翻译器）。
- 控制中心只写用户数据（`bmzs.txt`、`xiaobai_learned.tsv` 由 Lua 管理），不直接改 Lua 脚本；路径修复由 rime-scheme 在独立 `scheme/` 方案文件中完成。

## 8. 给 gui-settings / gui-installer 的可执行结论

### 8.1 给 gui-installer（一键部署安装工具）

1. **依赖/环境检查必须包含**（均可通过公共核心库探测）：
   - fcitx5 与 fcitx5-rime 插件（`/usr/share/fcitx5/addon/rime.conf`、`/usr/share/fcitx5/inputmethod/rime.conf`）；fcitx4（`fcitx`、`fcitx-rime`、`librime-data` 系列）已在 UOS 20 工作树（t17 收尾 t3）完成全量构建（127/127 步）、CTest（28/28、7056 checks）与 `--check` 实机验证；
   - `rime_deployer`、共享数据目录 `/usr/share/rime-data`、Lua 插件（fcitx5 用 `librime-plugin-lua`；fcitx4 由随包 Rime Lua 运行库部署到用户目录提供）（`xiaobai_emoji`/`xiaobai_learning`/`t9_code_comment` 需要 Lua）；
   - `onboard`（1.4.x）及用户布局目录 `$XDG_DATA_HOME/onboard/layouts/`；`fcitx5-remote`；可选 `fcitx5-configtool`（用于外观设置入口）；
   - **不要**检查/安装 `librime-plugin-predict`（首版不支持联想提示）、`t9s2t` 资产。
2. **安装内容**（仅用户级方案文件、布局与 fcitx4 Rime Lua 运行库；Rime 引擎、librime、fcitx5-rime、rime_deployer 直接复用系统现有安装，不替换系统库；默认构建不编译 Rime，随包运行库在 UOS 20 上预编译）：
   - Rime 方案装入选定的 Rime 用户目录（fcitx5 默认 `$XDG_DATA_HOME/fcitx5/rime`，绝不写 `/usr/share/rime-data`）；
   - onboard 资源安装到 `$XDG_DATA_HOME/onboard/layouts/xiaobai-t9.onboard` 与 `xiaobai-t9.svg`（随安装事务备份/回滚，不覆盖系统 `/usr/share/onboard`；`t9-onboard` 启动前也会幂等自动部署）；
   - 启用方案通过 `RimeCustomPatch` 按共享目录实际存在的 `<id>.schema.yaml` 生成/合并用户 `default.custom.yaml` 的**显式 `schema_list`**（保留可用共享项、用户可用项与注释/其它 patch 键，确保 `xiaobai_simp`，幂等；移除旧 `schema_list/+` 追加语义；共享 `default.yaml` 不可解析时回退旧追加行为），不覆盖用户已有配置、不写 `/usr/share/rime-data`；部署用 `rime_deployer --build`；
   - 已安装 fcitx5 时按需合并/启用 Rime 输入法（仅用户配置，修改前备份并可回滚）；
   - fcitx4 下把随包 Rime Lua 运行库的 `fcitx-rime.so` 与 `librime.so.1` 部署到 `$XDG_CONFIG_HOME/fcitx/lib`，并写入标记 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json`（仅用户目录、原子替换、拒绝符号链接/非普通文件；fcitx5 跳过）。
3. **诊断复用**：安装工具与 6.2 的诊断项及 7 个修复动作（含 `install-rime-runtime`）保持一致，安装完成后给出“下一步”：从控制中心启动 onboard T9 布局、验证 `64486` 输入。

### 8.2 原审计缺口与 t3/t6 落实结果

1. **`OnboardAdapter` 用户布局目录（已落实）**：`availableLayouts()` 合并 `$XDG_DATA_HOME/onboard/layouts/*.onboard`（用户优先去重），`isLayoutAvailable("xiaobai-t9")` 与 `startCommand()` 识别自定义布局，默认布局优先 `xiaobai-t9`（否则 Phone/Compact）；布局与 SVG 由安装器事务安装到用户布局目录，`t9-onboard` 启动前也会幂等自动部署（t10）；控制中心“启动屏幕键盘（Onboard）”与三个桌面入口均使用 `t9-onboard --layout xiaobai-t9 --size 380x413`（包装器按用户配置绘制背景，启动前自动部署用户布局与 fcitx4 下的随包 Rime Lua 运行库，跳过自身定位系统 onboard，参数原样透传；找不到 onboard 时以退出码 127 报错）。
2. **`RimeCustomPatch` 方案级 `xiaobai_simp.custom.yaml`（已落实）**：支持用户 Rime 目录内 `xiaobai_simp.custom.yaml` 的 `patch:` 合并/移除，保留用户已有其他键；仍禁止写共享 schema/共享数据目录。`bmzs.txt` 由控制中心/用户目录写入，`t9_code_comment.lua` 已改为读取 `rime_api.get_user_data_dir() .. '/bmzs.txt'`。
3. **控制中心设置范围（已实现）**：T9 设置页实现全部受管键：选词记忆、短语组合、编码提示（99/0）、数字/拼音编码展示（`bmzs.txt` 1/0）、候选数量（1–9）、超四字联想、emoji、颜文字、19 组模糊音（逐项）、7 键分隔/筛选、方向键光标/翻页、多一码，并提供应用（保存 + 部署 + 重载）与恢复 T9 默认（仅回退受管键，保留 `simplifier/opencc_config` 等用户键）；写入经事务（提交前原子性不变，提交后失败不自动回滚，保留已保存文件并提示「已保存/未生效，可重试或手动重启 fcitx」），离线只读。联想提示、输入码提示、候选大小、候选方向在 Linux 无对应能力，只做说明（不写无效 patch）；语音为范围外；皮肤由皮肤页管理（见 §7.3）。受管键协议（`docs/rime-audit.md` §5.7）已通过隔离部署与 keysym 探针验证（§7.4）；上游 `hua => fa` 标签与实际规则（`derive/^f([ao])/hu$1/`）相反，界面按实际规则呈现。
4. **Lua 依赖（已落实）**：rime-scheme 交付的 `t9_code_comment.lua` 从 Rime 用户目录读取 `bmzs.txt`，不再使用 `%APPDATA%\Rime`；fcitx4 缺少 `librime-plugin-lua` 时由随包 Rime Lua 运行库（`linux/vendor/rime-lua/`）提供 Lua 能力，安装器、控制中心 `install-rime-runtime` 修复动作与 `t9-onboard` 启动前均会将其部署到用户 `$XDG_CONFIG_HOME/fcitx/lib`。
5. **fcitx5-rime 实测接口**（已用于控制中心/安装工具）：
   - `fcitx5-remote --check`（退出码 0=运行）、`fcitx5-remote`（状态 0/1/2）、`-n`（当前输入法名）、`-r`（重载配置）、`-s <im>`（切换输入法）；
   - D-Bus（会话总线）：服务 `org.fcitx.Fcitx5`；`/rime` 接口 `org.fcitx.Fcitx.Rime1` 方法 `GetCurrentSchema()`、`IsAsciiMode()`、`ListAllSchemas()`、`SetAsciiMode(b)`、`SetSchema(s)`；`/controller` 接口 `org.fcitx.Fcitx.Controller1` 方法含 `ReloadConfig()`、`ReloadAddonConfig(s)`、`SetCurrentIM(s)` 等（以上为本环境只读内省实测）；fcitx4 使用 `fcitx-remote` 与用户 profile 路径，运行状态判定已按真实语义修复并在 UOS 20 原机复核（§16.1、§16.3）；未实现 fcitx4 Rime D-Bus 方案查询（`current-schema` 在 fcitx4 下提示未实现），真实写 fcitx4 profile 与端到端输入未实机验收；
   - 部署：`rime_deployer --build [user_data_dir] [shared_data_dir] [staging_dir]`；patch 辅助：`rime_patch config_id key [yaml]`；
   - fcitx5-rime 配置键（字符串核实）：`PreeditMode`、`SwitchInputMethodBehavior`、`Shared Input State`、`UserDataDir`；classicui 配置 `$XDG_CONFIG_HOME/fcitx5/conf/classicui.conf` 键：`Vertical Candidate List`、`Font`、`MenuFont`、`Theme`、`DarkTheme`等。
6. **Onboard 显隐与控制（现状）**：控制中心状态页提供以 `xiaobai-t9` 启动、设为用户默认布局与打开安装器；控制中心内置托盘经 `OnboardAdapter` 调用 D-Bus `Show`/`Hide`/`ToggleVisible`，实现显示、隐藏、切换；在控制中心内切换任意其他 Onboard 布局仍未实现，由 Onboard 自身界面负责。Qt5/DTK5 与 fcitx4 路径已在 UOS 20 原机 172.16.83.128 工作树完成本轮全量构建、CTest 28/28（7329 checks，见 `docs/verification.md` §17；alpha1-3 历史 7215 checks 见 §16.2；历史 alpha1-2 7189 checks 见 §15；t17 收尾历史 127/127 步、7056 checks 见 §13.3）、真实 DDE 运行状态/重载与 status0 夹具复核（§16.3）、真桌面标题栏/页面核验与 `t9-onboard` 布局加载/`move` 拖动验证（t17/t10/t11）；fcitx4 profile 写入与端到端输入仍未实机验收；主树 Deepin 25 环境未运行 fcitx4。

### 8.3 需与 rime-scheme 对齐的事项（已对齐，t1 定稿）

- `t9_code_comment.lua` 改为读取 `rime_api.get_user_data_dir() .. '/bmzs.txt'`（Linux 用户目录），避免 `%APPDATA%` 硬编码（已在 `scheme/` 落地）；
- rime-scheme t1 已确认并定稿（规则全文见 `docs/rime-audit.md` §5.7）：**全部**用户可见 T9 设置通过 `xiaobai_simp.custom.yaml` / `default.custom.yaml` / `bmzs.txt` 的用户级配置落地，不修改 `scheme/` 交付方案或共享 `/usr/share/rime-data`；`xiaobai_simp.custom.yaml` 原生支持 `xiaobai/learning`、`xiaobai/combine`、`translator/spelling_hints`、`custom_phrase/enable_completion`、`xiaobai/emoji`、`xiaobai/kaomoji`、`speller/algebra`（整表）、`speller/delimiter`、`key_binder/bindings`（整表）；`default.custom.yaml` 支持 `menu/page_size`；写入时必须保留用户已有其他键（含 `simplifier/opencc_config`、`schema_list`），不得整文件重写。**`@before` 插入不可行**：`RimeCustomPatch::validatePatchKey` 拒绝 `@` 键，且顺序敏感列表（`speller/algebra`、`key_binder/bindings`）只能整表替换（`speller/algebra/+` 追加无法把模糊音放到两次 `xform` 之间）；`scheme/` 无需为开关改造锚点，交付的 `scheme/xiaobai_simp.schema.yaml` 保持上游结构（仅增挂 `lua_translator@*xiaobai_kaomoji`）；
- 颜文字：不把 `ywz` 并入主词典（不改 `xiaobai.dict.yaml`/`import_tables`），改为随负载分发 `dicts/ywz.dict.yaml` + 新增 `lua/xiaobai_kaomoji.lua`，由 `xiaobai/kaomoji` 开关控制；emoji：在 `xiaobai_emoji.lua` 增加 `xiaobai/emoji` 开关（默认开），不再写上游无效的 `simplifier@emoji_suggestion`；
- 外观类（输入码提示、候选大小、候选方向）与联想提示在 Linux 无对应 Rime 补丁目标，控制中心只说明并引导 fcitx5 配置，不写 `weasel.yaml`/`preedit_type`/`font_point`/`style/horizontal`/`predictor` 等无效或危险键；
- `xiaobai_simp.custom.yaml` 作为方案级用户补丁文件名需与 `scheme/` 方案文件/部署方式一致（Rime 用户目录内，不修改共享数据目录）。

## 9. 验证记录（可复现证据）

分支基线说明：主工作树 `wip/t9-linux-polish-20261222-1717` 当前为 alpha1-3 fcitx4 运行状态判定修复与文档/翻译同步后的最终状态（2026-12-26；含 DTK 原生重构、t10–t16、t12 许可证、t7 文档/翻译、t17 双分支标题栏收尾、alpha1-2 T0 修复与 alpha1-3 fcitx4 修复）：当前最终 Debian 包版本 `0.1.0.0~alpha1-3`（运行时/`version.h`/`--version` 仍 `0.1.0.0~alpha1`，为既定设计）；当前轮次 t27/t26：Deepin 25 `.tmp/uos-control-center-audit/verify/deepin-build-fc03-r3` 全新构建、CTest 28/28（7220 checks：C++ 6956 + wrapper 264）；UOS 20 工作树 `.tmp/uos-v20`（未提交）在原机 172.16.83.128 Ninja 干净构建、CTest 28/28（7329 checks：C++ 7065 + wrapper 264），F-C03 真实产品链路安装器按版本适配 schema、librime 1.4.0 零 invalid key binding（§17）；历史 alpha1-3 计数见 §16；历史 alpha1-2 真机 Rime 部署事务全链路（§15）与真桌面 DXCB 单标题栏/页面核验（§13.3）保留。alpha1-3 包：Deepin 25 12,167,928 字节（SHA-256 `14dec235…b26f0`，t4）、UOS 20 12,100,532 字节（SHA-256 `f6e0c206…0daf`，t3）；历史 alpha1-2 包（Deepin 25 12,161,568 字节 `f04aa556…9b5e4d`、UOS 20 12,100,996 字节 `53200a12…41b97`）、alpha1-1 包（Deepin 25 12,151,244 字节 `bfb238ba…b2e657`、UOS 20 12,086,728 字节 `4bec3dc6…d932375`）、中间 alpha2 `.deb`（主树 t18 11,155,128 字节、UOS t11 12,068,040 字节，SHA-256 `4728eeb1…4264e`）与 UOS t3 旧规则 alpha1 包仅作历史；历史归档 `.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz`（15,434,191 字节，SHA-256 `ae2860f8…5602a`）保留。记录写在主树 `docs/verification.md` §1–§3、§13–§16、`docs/packaging.md` §5 与该工作树文档（历史 t5/t6 见 §7、§12）。两份工作树均保持开放，未执行 `commit`/`push`/`merge`。

> 编号说明：历史 t17（2026-12-22）指设置 algebra 字母映射修复（`settings_store.cpp` kMapping）；本轮 t17（2026-12-24）指双分支标题栏收尾，二者不是同一批工作，见 `docs/verification.md` §13 与 §10.3。

| 检查 | 命令/来源 | 结果 |
| --- | --- | --- |
| onboard 安装与布局 | `ls /run/host/rootfs/usr/share/onboard/layouts`；阅读 `Onboard/Config.py`、`LayoutLoaderSVG.py`、`OnboardGtk.py` | 7 个系统布局，无 T9；用户布局目录 `$XDG_DATA_HOME/onboard/layouts` 优先；布局需配套 SVG；D-Bus 服务/路径/方法与 `OnboardAdapter` 一致 |
| fcitx5 运行状态 | `.tmp/toolchain/bin/t9-host-run /run/host/rootfs/usr/bin/fcitx5-remote --check` / `fcitx5-remote` / `fcitx5-remote -n` | 退出码 0；状态 `2`；当前输入法 `rime`（仅只读探测） |
| fcitx5-rime D-Bus | `dbus-send --session --print-reply --dest=org.fcitx.Fcitx5 /rime org.freedesktop.DBus.Introspectable.Introspect`；调用 `GetCurrentSchema` | 接口 `org.fcitx.Fcitx.Rime1` 及 5 个方法已确认；当前方案只读查询为 `wubi86` |
| Rime 工具 | 阅读 `/usr/share/doc`/二进制字符串与核心头文件 | `rime_deployer --build`、`rime_patch` 存在；librime 无 predict 插件符号 |
| T9 设置项方案支持（t1） | `docs/rime-audit.md` §5.7 与 §7.4；隔离夹具 `.tmp/probe/t1-settings/`（历史夹具，已清理；每用例独立 Rime 用户目录，rootfs 加载器调用宿主 `rime_deployer --build` + `rime_probe` 注入 `KP_*` keysym）；补丁样例 `patch-fuzzy-zh_ch_sh_to_zcs`、`patch-duoyima`、`patch-delim7`、`patch-filter`、`patch-dirs-page`、`patch-dirs-cursor`、`patch-kaomoji.yaml`、`patch-spell0.yaml` | 模糊音单组/19 组全开、多一码、7 键分隔/筛选、方向键光标/翻页、emoji 开关、颜文字开关及全部组合均部署成功（含 2 success/0 failure）并探针验证；`scheme/xiaobai_simp.schema.yaml` 增挂 `lua_translator@*xiaobai_kaomoji`，`scheme/lua/xiaobai_emoji.lua` 增 `xiaobai/emoji` guard，新增 `scheme/lua/xiaobai_kaomoji.lua` 与 `scheme/dicts/ywz.dict.yaml`；共享 `/usr/share/rime-data/default.yaml` SHA-256 保持 `dd55653a…45382`、mtime 不变 |
| 上游配置/键位 | 临时副本路径 `.tmp/upstreams/xiaobai-t9/output/data/xiaobai_simp.schema.yaml`、`weasel.yaml`、`lua/*.lua`、各工具 `*.cs`（历史临时路径，已清理） | 见正文逐项引用（未修改上游文件） |
| 控制中心 GUI（历史：t17 复验承接 t16；t18 独立复审再次确认） | `linux/scripts/build.sh --build-dir .tmp/repair2-build`（t17）与干净构建 `.tmp/t18-build`（t18）；CTest 16/16、2038 checks（`.tmp/repair2-build.log`，49.43 s；`.tmp/t18-logs/ctest.log`，46.55 s）；隔离 XDG 下运行 `--screenshot` 冒烟 | t17/t18 当时（方案 19 个负载、16 项测试）构建与测试通过，其中 `tst_settings_core` 182 项、`tst_settings_ui` 181 项全部 PASS；一次性临时目录已清理，数据仅作历史；当前结果见下一行 |
| 集成回归（t8，2026-12-22） | `.tmp/t8-build`（Qt6/DTK6、fcitx5、`T9_BUILD_SETTINGS=ON`、`T9_BUILD_TESTS=ON`）；`.tmp/toolchain/bin/t9-run setpriv --bounding-set=-dac_override ctest --test-dir /mnt/.tmp/t8-build --output-on-failure` | **26/26 通过、6257 checks**（C++ 25 项 6153 + `tst_onboard_wrapper` 104）；控制中心 5 页与安装器 4 页交付截图重新生成；详见 `docs/verification.md` §1–§3 |
| F1 修复回归（t17，2026-12-22） | `.tmp/t17-build` 全新配置/编译；`.tmp/toolchain/bin/t9-run setpriv --bounding-set=-dac_override ctest --test-dir /mnt/.tmp/t17-build --output-on-failure`（另跑 `-V`） | **26/26 通过、6335 checks**（C++ 25 项 6231 + `tst_onboard_wrapper` 104）；`tst_settings_core` 274 checks（+78：26 字母映射含 `'z'→'3'`、默认 52 条/Filter 54 条 xform、落盘无 NUL 且保留用户键）；详见 `docs/verification.md` §3.1、§10.3 |
| 集成回归（t8，2026-12-22，历史） | `.tmp/t8-build` 全量 CTest 与 `.tmp/t8-doc` 隔离夹具 | 26/26 通过（含 `tst_t9_settings_page` 464、`tst_skin_store` 1009、`tst_skin_page` 501、`tst_onboard_background` 153、`tst_tray` 158、`tst_control_center_e2e` 71、`tst_onboard_layout` 1107、`tst_onboard_wrapper`、`tst_package_layout`、`tst_install_tree`、`tst_i18n`）；详见 `docs/verification.md` |
| alpha1-3 fcitx4 运行状态修复回归（t1/t3/t4，2026-12-26） | 主树 `.tmp/fcitx4-fix/deepin` 全新构建与全量 CTest；UOS 原机 172.16.83.128 `.tmp/uos-v20` 构建/CTest + 真实 DDE fcitx4 运行状态/重载/status0 夹具复核；`.tmp/fcitx4-fix/{impl,uos,deepin}/report.md` | **28/28 通过**：主树/Deepin 25 7054 checks（C++ 6790 + wrapper 264）、UOS 原机 7215 checks（C++ 6951 + wrapper 264）；`fcitx-remote` 退出 0 且 stdout `0`/`1`/`2` 均判运行中、仅非 0 退出码判未运行、空/未知输出无法确认；alpha1-3 deb：Deepin 12,167,928 B（`14dec235…`）、UOS 12,100,532 B（`f6e0c206…`）；见 `docs/verification.md` §16 |
| 历史 alpha1-2 双树修复回归（t1/t3/t4/t9/t11/t12，2026-12-25） | 主树 `.tmp/t0-uos-rime/deepin/build` 全新构建与全量 CTest；UOS 真机 `~/t9-uos/t0-uos-rime/final-build-on` 构建与全量 CTest + 安装事务全链路；`.tmp/t0-uos-rime/{impl,uos,deepin}/report.md` | **28/28 通过**：主树 7028 checks（C++ 6764 + wrapper 264，`tst_rime_patch` 197、`tst_dependency_installer` 78、`tst_install_service` 250、`tst_installer_core` 322、`tst_package_layout` 162）；UOS 真机 7189 checks（C++ 6925 + wrapper 264，`tst_installer_core` 404、`tst_dependency_installer` 82）；T0 Rime 部署修复（显式 `schema_list` 合并）与 UOS/Deepin 方案包映射（仅建议不自动安装）；alpha1-2 deb：Deepin 12,161,568 B（`f04aa556…`）、UOS 12,100,996 B（`53200a12…`）；见 `docs/verification.md` §15 |
| 主树 t17 收尾回归（t1/t2/t4，2026-12-24，历史） | `.tmp/t20-build`（Qt 6.8.0 / DTK 6.7.52）干净配置/构建；`.tmp/toolchain/bin/t9-run ctest --test-dir /mnt/.tmp/t20-build`；真桌面 `t9-settings`/`t9-installer`；`.tmp/t17-docs/logs/ctest-main-verbose.log` | **28/28 通过、6885 checks**（C++ 27 项 6621 + wrapper 264，含 `tst_window_platform` 42）；真桌面单条 DTK 标题栏（图标/居中标题/关于·退出菜单/窗口按钮）、五页与侧栏、四页与 6 开关高级选项、`--self-test` 通过；9 张截图重拍；见 `docs/verification.md` §13.2、§3.5 |
| 主树历史回归（t5，2026-12-23，历史） | `.tmp/toolchain/bin/t9-cmake --build .tmp/t5-deepin-build -j6`；`.tmp/toolchain/bin/t9-run setpriv --bounding-set=-dac_override ctest --test-dir /mnt/.tmp/t5-deepin-build --output-on-failure` | 27 项全部通过、6843 checks（C++ 26 项 6579 + `tst_onboard_wrapper` 264）；9 张 docs/images 截图由当时最终构建重生成并目检；见 `docs/verification.md` §1–§3、§12 |
| UOS 20 t17 收尾回归（t1/t3/t4，2026-12-24） | 远端 `~/t9-uos/t20-build` 干净构建与全量 CTest；真桌面生产前缀运行 `t9-settings`/`t9-installer`（`QT_QPA_PLATFORM=xcb`、bwrap、隔离 XDG）；`xprop`/`xwininfo`；`.tmp/t17-docs/logs/ctest-uos-verbose.log` | **127/127 步、28/28 CTest、7056 checks**（C++ 27 项 6792 + wrapper 264）；DXCB extents `1,1,1,1`、单条 DTK 标题栏（设置绿图标/安装器蓝图标）、五页/侧栏与四页/6 开关高级选项、三模式 `--self-test` 通过；9 张截图重拍；历史归档与 t11 probe 证据保留；已知 F1 见 §13.3；见 `docs/verification.md` §13.3 |
| UOS 20 历史复验（t6/t11，2026-12-23，历史） | `.tmp/uos-v20` 干净构建与全量 CTest；真桌面运行 `t9-settings`/`t9-installer`/`t9-onboard`；`t9-installer --check` 与 probe9 | 123/123 目标、27 项全部通过、7014 checks（C++ 26 项 6750 + wrapper 264）；真桌面五页/四页核验、t10 布局自动部署与 `move` 拖动、t11 随包 Rime Lua 运行库 probe9 通过、alpha2 `.deb` 12,068,040 字节（SHA-256 `4728eeb1…4264e`）；见 `docs/verification.md` §7、§12 |
| DTK 原生界面重构回归（t2/t3/t4，2026-12-23） | 主树 t5 与 UOS t6 构建/ctest；离屏截图与 `tst_settings_ui`/`tst_t9_settings_page`/`tst_skin_page`/`tst_installer_offscreen` | 设置外壳/五个页面、T9、皮肤（10 项颜色编辑 + 8 组图片）、诊断/关于页与安装器四页均切换为 DTK 原生控件；`tst_installer_offscreen` 101（主）/108（UOS）、`tst_skin_page` 664、`tst_t9_settings_page` 464；见 `docs/verification.md` §12.1 |
| 许可证/翻译/文档终态（t7/t12，2026-12-23；t4 复核 2026-12-24；alpha1-3 t5 同步 2026-12-25） | `lupdate`/`lrelease`、SPDX/许可证核对、文档同步 | GPL-3.0-or-later 与 GPLv3 全文落盘，SPDX 两树各 109 文件；翻译（alpha1-2 t5 按最终代码 `lupdate -no-obsolete` 同步并 `lrelease`）：主树与 UOS 树各 4 份 `.ts`（t9-installer/t9-settings × en_US/zh_CN）均 0 unfinished / 0 obsolete / 0 空翻译（条数以各树 `.ts` 为准，见 `docs/verification.md` §3.3 与 §15）；`tst_i18n` 105 checks 通过；文档双树按 alpha1-3 同步；见 `docs/verification.md` §3.3、§13.4、§15 |

隔离 XDG 下的 `xiaobai_simp.custom.yaml` patch 经 `rime_deployer` 部署与输入探针（`KP_6`/`KP_4` → `64`）已由 t14/t16/t18 历史集成验证完成（当时方案 19 个负载），见 `docs/verification.md` §4；t8 当时树用假 `rime_deployer` 夹具验证安装事务（21 个负载、25 路径）。UOS 20 t11 probe9 已用随包 Rime Lua 运行库验证 emoji、编码提示、选词记忆与短语组合；Onboard 自定义布局已在 UOS 真桌面验证加载用户布局与 `move` 拖动（t10）。仍需补做：Onboard 其余按键的正确点击输入、真实 fcitx5 重载与切换、真实 fcitx4 端到端输入、UOS 深色主题与 1.5× 缩放、真实 `.deb` 安装/卸载以及真实托盘宿主渲染；主树 Deepin 25 环境仍不运行 fcitx4。
