# 小白 T9 控制中心（Linux 首版）

控制中心是上游 Windows 配套工具 `t9configui` 与 `helpme` 的 Linux 重构，使用 DTK/Qt/C++ 编写，位于 `linux/settings/`，可执行文件名为 `t9-settings`。它只通过公共核心库（`linux/include/t9linux/`）操作用户 XDG 目录与 fcitx / Rime / Onboard 的公开接口，不修改系统文件，不注入或拦截键盘事件。工具映射依据见 `docs/tool-mapping.md`。

## 交付物

| 路径 | 用途 |
| --- | --- |
| `linux/settings/src/main.cpp` | 入口：`--page`、`--lang`、`--offline`、`--screenshot <PNG>` |
| `linux/settings/src/mainwindow.*` | 主窗口、侧边导航、状态栏、页面切换 |
| `linux/settings/src/pages.*` | 状态概览、T9 设置、诊断与修复、关于四个页面 |
| `linux/settings/src/settings_store.*` | 读取/合并/写入受管 Rime patch 与 `bmzs.txt`，恢复默认 |
| `linux/settings/src/settings_service.*` | 写入后的部署/重载、启动 fcitx、切换 rime 输入法、启动 Onboard、设置默认 Onboard 布局 |
| `linux/settings/src/diagnostics.*` | 离线 21 项 / 在线 23 项只读诊断与 6 个修复动作（在线追加当前输入法、当前 Rime 方案两项运行态检查） |
| `linux/settings/tests/` | 核心（`tst_settings_core`）与离屏界面（`tst_settings_ui`）测试 |
| `linux/resources/onboard/xiaobai-t9.onboard`、`xiaobai-t9.svg` | T9 九宫格 Onboard 用户布局唯一资产（由安装器事务安装到用户目录） |
| `linux/resources/icons/hicolor/scalable/apps/`、`linux/resources/desktop/` | 两套应用图标与桌面入口（`<appid>.installer`、`<appid>.settings`，`<appid>`=`cn.org.huansoft.xiaobai-t9-ime`），经 `cmake --install` 安装到 `share/icons/hicolor/scalable/apps/` 与 `share/applications/` |

## 页面与功能

### 状态概览

- 运行环境：系统与内核、输入法框架（fcitx5/fcitx4）及可执行文件、addon 配置、运行状态、当前输入法与当前 Rime 方案（仅运行态探测时查询）、用户 Rime 目录、librime 版本/插件/共享数据、Onboard 与用户布局 `xiaobai-t9`、T9 方案启用状态、版本（Qt/DTK）。
- 操作按钮（离线模式或框架不受支持时禁用写入/外部命令）：
  - **启用 T9 方案**：写入用户 `default.custom.yaml` 的 `schema_list` 并部署 Rime、按需重载 fcitx；
  - **重新部署 Rime**：`rime_deployer --build`；
  - **重载 fcitx**：执行前二次确认 fcitx 在运行，未运行或无法确认则拒绝调用 `fcitx5-remote -r` / `fcitx-remote -r`。fcitx5 运行判定要求 `fcitx5-remote --check` 退出码为 0 且输出为可识别状态（`0`/`1`/`2` 或空）并满足：空输出需会话总线可连或可见匹配的 fcitx5 进程；输出 `1` 需会话总线与进程证据同时成立；输出 `0`/`2` 需两者之一成立；非 0 退出码或无法识别输出均不视为运行中（空/`1` 又无证据时给出无法确认原因）。fcitx4 仅有代码级兼容判定（`fcitx-remote` 退出 0 且输出 `1`/`2`，未在 fcitx4 环境验证）；
  - **启动 fcitx**：在未运行时启动 `fcitx5`/`fcitx`；
  - **启动屏幕键盘（Onboard）**：`onboard --layout xiaobai-t9 --size 380x360`（要求 Onboard 与用户布局均已安装）；
  - **切换到 T9（rime）输入法**：`fcitx5-remote -s rime`（fcitx4 为 `fcitx-remote -s rime`），不注入按键；
  - **设为默认 Onboard 布局**：用户级 `gsettings set org.onboard layout xiaobai-t9`（不修改系统级 schema/配置）；
  - **刷新状态**：重新探测环境。

### T9 设置

首版只管理以下 6 项，全部位于用户 Rime 目录（fcitx5 为 `$XDG_DATA_HOME/fcitx5/rime`，fcitx4 为 `$XDG_CONFIG_HOME/fcitx/rime`，以框架与已有配置为准）：

| 界面项 | 写入位置/键 | 取值与默认 | 说明 |
| --- | --- | --- | --- |
| 选词与改词记忆 | `xiaobai_simp.custom.yaml` → `patch: xiaobai/learning` | 布尔，默认 `true` | 由 `xiaobai_learning.lua` 读取 |
| 短语组合 | `xiaobai_simp.custom.yaml` → `patch: xiaobai/combine` | 布尔，默认 `true` | 由 `xiaobai_learning.lua` 读取 |
| 编码提示 | `xiaobai_simp.custom.yaml` → `patch: translator/spelling_hints` | `99`（开）/`0`（关），默认开 | 候选显示编码提示 |
| 超四字联想 | `xiaobai_simp.custom.yaml` → `patch: custom_phrase/enable_completion` | 布尔，默认 `false` | 短语联想/补全 |
| 候选数量 | `default.custom.yaml` → `patch: menu/page_size` | 整数 1–9，默认 `9` | T9 默认每页 9 个 |
| 数字编码提示 | `bmzs.txt` | `1`=数字编码，`0`=拼音编码，默认 `0` | `t9_code_comment.lua` 每次调用直接读取，无需重新部署 |

- 写入前先校验取值并读取现有文件；合并时保留用户已有的其他 patch 键，不覆盖整个文件，且通过核心库 `Transaction` 做备份/原子替换。
- 复选框不依赖 DTK/Fusion 样式默认 indicator：自绘指示框（未勾选为空心框、已勾选为强调色实心框加对勾）与显式状态徽标（`已开启` / `已关闭`），颜色取自 `QPalette` 并保留可见的键盘焦点框；禁用态降低饱和度但仍保持开/关可辨。仍为 `QCheckBox`，`text()` 保持原始选项名，保留 Space 切换与无障碍勾选状态，并通过 `accessibleDescription()` 与 `t9StateText`/`t9Checked` 动态属性暴露同一状态文本。
- “应用后重新部署 Rime”“应用后重载 fcitx（仅运行时）”两个开关默认开启；部署/重载失败如实报告，但不会自动回滚已写入的设置文件，可修正后重试或点击“恢复默认”。
- **恢复默认**：仅移除/回退本页受管的 6 个键对应的受管项（`default.custom.yaml` / `xiaobai_simp.custom.yaml` 中只删受管键，`bmzs.txt` 直接移除、读取时按默认 `0`/拼音处理），保留用户其他自定义；不触碰 fcitx5 全局配置与共享 schema。
- **重新读取**：丢弃界面未保存修改，从磁盘重新加载。
- 首版不提供、不写无效 patch 的项目（页面内有明确说明）：模糊音、7 键布局、多一码、方向键功能、颜文字/emoji 开关、Weasel 皮肤（t9skin）、候选界面（ceui）、语音识别（t9s2t）；候选大小/方向/输入码提示属于 fcitx5 classicui/rime 配置，首版不直接改写，请用 `fcitx5-configtool`。

### 诊断与修复

- 只读检查分为运行环境、Rime 数据、方案状态、屏幕键盘四组；每项给出级别、详情与可用修复动作；底部显示汇总（错误/警告/提示/正常数量）。离线只读模式（`--offline`、`--screenshot` 或未探测运行态）共 21 项；在线且识别到受支持框架时追加 `input-method`（当前输入法）与 `current-schema`（当前 Rime 方案）两项共 23 项，输入法服务未运行时这两项如实标注“跳过查询”，不执行外部命令。`tst_settings_core` 用夹具环境覆盖了离线 21 项与在线（运行中、未运行）均 23 项及追加项/跳过分支；真实在线查询（fcitx5-remote -n、Rime 插件 D-Bus）仍未在本环境实测。
- 6 个修复动作：启用 T9 方案、重新部署 Rime、重载 fcitx、启动 fcitx、启动屏幕键盘（Onboard）、切换输入法；均复用状态页同一套核心库调用。
- 离线模式（`--offline` 或 `--screenshot`）不做运行态探测（当前输入法/当前方案/Onboard 是否运行显示为未探测），修复按钮禁用；仅做只读文件检查。

### 关于

版本与 Qt/DTK 版本、首版诚实边界、工具重构对照、用户的 Rime 与 Onboard 数据路径。所有写入仅发生在用户 XDG 目录。

## 安全与兼容边界

- 不修改 `/usr/share/rime-data/default.yaml` 或 `/usr/share/onboard`、`/usr/share/glib-2.0/schemas` 等系统路径；不调用全局键盘钩子、evdev/uinput、XTest、xdotool 等按键注入/拦截手段。
- 仅使用公开接口：`rime_deployer`/`rime_patch` 读写用户 Rime 目录、`fcitx5-remote`/`fcitx-remote`、`onboard --layout`、用户级 `gsettings`、会话 D-Bus 查询。fcitx5 已在本环境实测；fcitx4 与 DTK5/Qt5 仅保留代码级兼容分支，未在旧环境验证。
- 诊断中的 fcitx5-rime 当前方案查询走只读 D-Bus（若可用），不写配置。
- Onboard 的显示/隐藏/切换其他布局未接入控制中心（由 Onboard 自身界面/托盘负责）；本页提供以 `xiaobai-t9` 启动与设为用户默认布局。
- 离线模式/`--screenshot` 下不执行外部命令与写操作，便于隔离验证与截图。

## 构建

在项目根目录（仓库约定：只写 `linux/build` 或 `.tmp/` 下的构建目录）：

```bash
# 完整构建并测试（控制中心随默认配置一起构建）
linux/scripts/build.sh --build-dir .tmp/settings-build

# 仅构建控制中心与它的测试
cmake --build .tmp/settings-build --target t9-settings tst_settings_core tst_settings_ui -j4
```

沙箱/宿主工具链不在默认 PATH 时，可通过 `T9_CMAKE`、`T9_CTEST`、`T9_CMAKE_ARGS_FILE` 或项目 `.tmp/toolchain/bin/t9-make`、`t9-run` 包装命令构建与运行（见 `linux/scripts/build.sh` 与 `docs/core-library.md`）。控制中心依赖 DTK Widget 与 Qt Widgets；Qt5/DTK5 仅在代码层面兼容。

## 运行

```bash
# 正常桌面会话下运行（需要 fcitx5/fcitx 等真实环境）
.tmp/settings-build/settings/t9-settings
.tmp/settings-build/settings/t9-settings --page t9
.tmp/settings-build/settings/t9-settings --offline      # 仅只读检查，不写文件、不执行外部命令

# 隔离冒烟（不触碰宿主 XDG；offscreen 仅用于离屏渲染/截图）
B=$PWD/.tmp/gui-smoke
QP=/run/host/rootfs/usr/lib/x86_64-linux-gnu/qt6/plugins
env -i HOME=$B/home XDG_CONFIG_HOME=$B/config XDG_DATA_HOME=$B/data \
    XDG_STATE_HOME=$B/state XDG_CACHE_HOME=$B/cache \
    T9_SYSROOT=/run/host/rootfs PATH=$B/bin:/usr/bin:/bin \
    QT_QPA_PLATFORM=offscreen QT_PLUGIN_PATH=$QP \
    QT_QPA_PLATFORM_PLUGIN_PATH=$QP/platforms \
    .tmp/toolchain/bin/t9-run .tmp/settings-build/settings/t9-settings \
    --screenshot $B/screenshots/status.png --page status
```

`--screenshot` 隐式启用离线模式，渲染窗口后保存 1000x780 PNG 并退出（需要 `QT_QPA_PLATFORM=offscreen` 或可用显示服务）。页面可选 `status`、`t9`、`diagnose`、`about`；非法参数返回 2。

`--lang <auto|zh_CN|en_US>`（默认 `auto`）选择界面语言：优先级为显式非 auto 值 > `T9_LANG` > `LC_ALL`/`LC_MESSAGES`/`LANG` > `zh_CN`（规范化接受 zh/en 常见变体）。翻译文件按 `<catalog>_{zh_CN,en_US}.qm` 仅从 `$T9_I18N_DIR`（必须绝对路径）或 `<appDir>/../share/t9linux/i18n`（安装规则 `share/t9linux/i18n`）加载，经 `XdgPaths::resolveSystemPath` 支持 `T9_SYSROOT`，不搜索当前工作目录或源码树；缺失翻译时回退源语言中文。当前已提取的翻译目录覆盖应用显示名与 `status`/`--lang`/截图等命令行帮助与错误文本（`t9-settings` 12 条消息、`t9-installer` 4 条消息，每语言均无 unfinished/obsolete）；完整 GUI 文案的翻译随界面打磨任务补充。`t9-settings --lang en_US --help` / `t9-installer --lang en_US --help`（隔离设置 `T9_I18N_DIR=<build>/translations`）已实测输出英文标题与帮助。

## 测试

```bash
# 核心测试（夹具隔离在 T9_TEST_TMP 下：假 fcitx5-remote/fcitx-remote/onboard/rime_deployer/gsettings 与临时 XDG）
rm -rf .tmp/test-settings-core
T9_TEST_TMP=$PWD/.tmp/test-settings-core \
    .tmp/toolchain/bin/t9-run .tmp/settings-build/settings/tst_settings_core
# 期望：PASS tst_settings_core (182 checks)

# 界面测试（离屏 Qt 平台；仅在 T9_TEST_TMP 下运行假命令与读写）
rm -rf .tmp/test-settings-ui
T9_TEST_TMP=$PWD/.tmp/test-settings-ui QT_QPA_PLATFORM=offscreen \
    QT_PLUGIN_PATH=/run/host/rootfs/usr/lib/x86_64-linux-gnu/qt6/plugins \
    QT_QPA_PLATFORM_PLUGIN_PATH=/run/host/rootfs/usr/lib/x86_64-linux-gnu/qt6/plugins/platforms \
    .tmp/toolchain/bin/t9-run .tmp/settings-build/settings/tst_settings_ui
# 期望：PASS tst_settings_ui (181 checks)
```

- 核心测试覆盖：设置读取/异常值提示/校验/合并写入/保留用户其他键/恢复默认、诊断项与修复动作、Onboard 布局与启动命令、切换输入法与默认布局命令构造、离线禁用、无框架行为。
- 界面测试覆盖：四页渲染、导航切换、可用/离线/未知框架三种场景下按钮启用状态、点击路径（经夹具日志文件断言实际命令）、写保护（离线点击不产生任何文件或命令）、错误提示；T9 复选框在启用/禁用与已选/未选下的自绘指示框、状态徽标、键盘焦点框和 Space 切换（离屏像素差异断言）以及可访问状态文本；截图写入 `$T9_TEST_TMP/tst_settings_ui/screenshots/{status,t9,diagnose,about,offline-status}.png`。
- 界面测试在未提供 `QT_PLUGIN_PATH`/`QT_QPA_PLATFORM_PLUGIN_PATH` 时，会从已加载的 `libQt6Gui`/`libQt5Gui` 路径推导并设置 Qt 插件目录，因此在 sysroot 包装器下直接运行 `ctest` 也能找到 `offscreen` 平台插件。
- 已执行结果（t17 复验承接 t16；t18 二次独立复审于干净构建 `.tmp/t18-build` 再次确认；2026-12-22，Deepin 25 宿主工具链，Qt 6.8.0 / DTK 6.7.52，干净统一构建 `.tmp/repair2-build`）：CTest **16/16** 通过（49.43 s，2038 checks，`.tmp/repair2-build.log`），其中 `tst_settings_core` 182 项检查、`tst_settings_ui` 181 项检查全部 PASS；统一构建生成的 `test-tmp/tst_settings_ui/screenshots/t9.png`（`.tmp/repair2-build/`，199974 字节）复现了可见勾选/未勾选与禁用态差异。交付图 `docs/images/settings-t9.png`（1000×780，sha256 `51c45cb1c44ad856fefc44a4b262581487055b33fcb129ced13b6fb5e973a767`）由 gui-settings 在 R4 整改后经 `.tmp/gui-smoke` 重新生成，t14 逐张目检确认已选为蓝底白勾 + `已开启`、未选为空心框 + `已关闭`、离线禁用态可辨（代理目检，非人工验收），t16 复核该图 SHA-256 未变；t18 独立复审复测 CTest 16/16 通过（46.55 s、2038 checks，`.tmp/t18-logs/ctest.log`），`tst_settings_core`/`tst_settings_ui` 继续 PASS，交付图与 8 张截图哈希未变。
- t2 公共基础回归（2026-12-22，`.tmp/t2-build`）：全量 CTest **18/18** 通过（最终复跑 36.65 s，首跑 65.89 s，2804 checks），`tst_settings_core` 182 checks、`tst_settings_ui` 181 checks 保持 PASS，新增 `tst_i18n` 103 checks PASS；`tst_install_tree`（110 checks）校验安装前缀包含 4 个 `.qm`、2 个应用 SVG 与 2 个 `.desktop`。`t9-settings --lang en_US --help` 与 `--lang zh_CN --help` 在隔离 `T9_I18N_DIR` 下分别输出英文与中文帮助，安装后的默认翻译目录为 `<appDir>/../share/t9linux/i18n`。旧 16/16 与 2038 checks 记录为 t17/t18 历史快照。

## 已知限制与未验证项

- 真实桌面会话中从控制中心点击写入、切换输入法、启动 Onboard、用户级 `gsettings` 持久化默认布局的端到端效果未实机验收；当前证据来自隔离夹具（假命令与临时 XDG）与离线离屏冒烟。测试中 `gsettings set org.onboard layout xiaobai-t9` 在隔离目录下退出 0，但随后读取未观察到持久化，真实桌面上的 Onboard 是否采用该默认布局需实测确认。
- T9 复选框的自绘样式只在离屏 Fusion/offscreen 环境下做了像素断言与截图目检；DTK 主题、深色模式、高 DPI 与真实桌面渲染尚未实机验收（绘制颜色均取自 `QPalette`，并有显式状态文本，不依赖平台 indicator 资源）。
- fcitx4 与 DTK5/Qt5 仅有代码级兼容，未验证；`fcitx4` 框架下不承诺写 fcitx4 自身 profile（Rime patch 仍写入用户 Rime 目录）。
- 用户 Rime 目录的确定依赖公共核心库 `FcitxController::rimeUserDir()`；未知框架时不显示设置表单。
- T9 设置页面只覆盖上表 6 项；上游 `t9configui` 其余功能均按 `docs/tool-mapping.md` 第 5 节边界处理。

统一构建（含 `tst_settings_core`/`tst_settings_ui`）与隔离 XDG 下的交付版离屏截图见 `docs/verification.md`。
