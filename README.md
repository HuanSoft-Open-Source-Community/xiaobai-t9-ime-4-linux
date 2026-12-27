# 小白 T9 输入法（Linux）

面向 Linux 桌面（主树 Deepin 25 与 UOS 20 工作树均已完成 alpha1-3 fcitx4 运行状态判定修复与全量测试/真机验证，见 [`docs/verification.md`](docs/verification.md) §3、§13、§16；alpha1-2 Rime 部署修复与历史重构见 §15、§7、§12–§14）的小白 T9 九宫格输入法：**Rime 方案负载 + 一键部署安装器 + 控制中心（含内置托盘）+ 公共核心库 + Debian 打包**。

> 当前最终 Debian 包版本为 **`0.1.0.0~alpha1-3`**（两树 `debian/changelog` 顶层条目与包版本断言；运行时/`version.h`/`--version` 仍为 **`0.1.0.0~alpha1`**，为既定设计，打包边界保持冻结，本轮未重打 `.deb`）。在 alpha1-3 包基础上，本轮完成 UOS 控制中心全量审计修复（F-C01..F-C15 / F-01..F-07，双树同步，见 [`docs/verification.md`](docs/verification.md) §17）：统一部署/重载互斥锁与 fcitx4 停止→部署→启动时序、取消写后自动回滚、单实例激活已有窗口、`StartupWMClass` 精确匹配、UI 防重入与浅色主题可读性问题 F1 修复。两树全量 CTest 均 **28/28**：主树/Deepin 25 **7220 checks**（C++ 6956 + wrapper 264，t27 最终字节复核）、UOS 20 原机 **7329 checks**（C++ 7065 + wrapper 264，t26）。alpha1-3 `.deb` 已产出并经解包/元数据核验：Deepin 25 12,167,928 字节（SHA-256 `14dec235…b26f0`）、UOS 20 12,100,532 字节（SHA-256 `f6e0c206…0daf`），详见 [`docs/packaging.md`](docs/packaging.md) §5 与 [`docs/verification.md`](docs/verification.md) §16；alpha1-3 之前各版本包仅作历史记录保留。

- **不替换系统 Rime 引擎**：直接使用系统已有的 `fcitx5-rime` / `fcitx4-rime`、`librime`、`rime_deployer` 与 `onboard`；仓库只提供 Rime 方案负载、原生 DTK/Qt C++ 工具、脚本与公共核心库。面向 UOS 20 等缺少 Lua 插件的 fcitx4/librime 1.4.0 环境，`linux/vendor/rime-lua/` 随包提供预构建的 Rime Lua 运行库（fcitx-rime 0.3.2、librime 1.4.0 + librime-lua、Lua 5.3.6），运行期仅部署到当前用户的 `$XDG_CONFIG_HOME/fcitx/lib`，不替换系统库、不写系统目录，fcitx5 环境跳过。
- **只写用户目录**：安装、配置、开关与备份恢复全部落在当前用户的 XDG 目录；不修改 `/usr/share/rime-data/default.yaml` 或 `/usr/share/rime-data` 下任何文件，不写 `/usr/share/onboard`。
- **安全合规**：项目不拦截/监听/重写/合成系统键盘事件，不使用全局键盘钩子或按键注入工具；T9 映射只由 Rime `key_binder` 与用户目录 custom patch 完成，屏幕键盘只使用 `onboard` 用户布局并由用户主动启动，详见[安全合规硬约束](#安全合规硬约束)。

> English overview: [English Overview](#english-overview)（与中文正文同步维护的摘要）。

## 交付物

| 交付物 | 位置 | 说明 |
| --- | --- | --- |
| Rime 方案负载 | `scheme/` | `manifest.json` 声明的 22 个条目（方案 1、主词典 1、导入词典 14（含 `ywz.dict.yaml`）、Lua 4（含 `xiaobai_kaomoji.lua`）、`default.custom.yaml` 模板 1；其中可安装方案负载 21 个）+ `README.md`，无引擎或二进制 |
| 一键部署安装工具 | `linux/installer/`（`t9-installer`） | DTK 原生 Widgets GUI（`DMainWindow`、`DTabBar` 4 页签、`DListView` 诊断/事务列表、`DTextEdit` 诊断日志、`DFrame` 安装选项、`DDrawer` 高级选项（由 `DCommandLinkButton` 切换、6 个 `DSwitchButton`）与 `DSuggestButton`/`DWarningButton`；默认 940×760，安装页可滚动，无自定义 QSS）：环境检查（就绪环境 17 项，随环境条件增减）、事务安装/备份/回滚、启用方案、配置 fcitx profile、可选 pkexec 依赖安装入口；说明见 [`docs/installer.md`](docs/installer.md) |
| 控制中心/设置 | `linux/settings/`（`t9-settings`） | DTK 原生 Widgets GUI（`DMainWindow` 200px 原生侧栏、`window_chrome` 统一标题栏（标题/图标/菜单键；仅 DXCB 或 offscreen/minimal 退出嵌入，见 §13.1）、`DSwitchButton` 开关、`DStyledItemDelegate` 列表、`DFrame`/`DPushButton`/`DCommandLinkButton`，无自定义 QSS）：状态概览、完整 T9 设置、皮肤与软键盘背景（含 10 项颜色编辑与实时离线预览）、诊断与修复（7 个修复动作）、关于 5 个页面，内置 SNI/DBusMenu 托盘（同进程，不新增第三程序）；离线只读模式、`--page status\|t9\|skin\|diagnose\|about` 与离屏截图；说明见 [`docs/control-center.md`](docs/control-center.md) |
| 公共核心库 | `linux/include/t9linux/`、`linux/src/`（`libt9linux.a`） | XDG 路径、环境探测、应用身份、i18n、Rime custom patch、fcitx profile、事务文件、Rime 部署、fcitx 重载、Onboard 适配（含 D-Bus 显隐/切换）、随包 Rime Lua 运行库部署（仅用户 XDG 目录）、依赖命令构造；说明见 [`docs/core-library.md`](docs/core-library.md) |
| 国际化与三入口资源 | `linux/translations/`、`linux/resources/icons/`、`linux/resources/desktop/` | `t9-installer`、`t9-settings` 两套 Qt 翻译源（`zh_CN`/`en_US`，`lrelease` 编译为 `.qm`，运行时可从 `$T9_I18N_DIR` 或安装前缀 `share/t9linux/i18n` 加载，`--lang`/`T9_LANG`/系统 locale 选择）；三套应用 SVG 图标与桌面入口（`<appid>.{installer,settings,keyboard}`，`<appid>`=`cn.org.huansoft.xiaobai-t9-ime`，随 `cmake --install` 安装到 `share/icons/hicolor/scalable/apps/` 与 `share/applications/`；软键盘入口 `Exec=t9-onboard --layout xiaobai-t9 --size 380x413`，经包装器启动系统 Onboard） |
| 软键盘启动包装器 | `linux/scripts/t9-onboard`（安装为 `<prefix>/bin/t9-onboard`） | Python 3 脚本：查找真实系统 `onboard`（跳过自身）并原样透传参数；启动前将随包 `xiaobai-t9.onboard`/`xiaobai-t9.svg` 原子部署到当前用户 `$XDG_DATA_HOME/onboard/layouts/`（拒绝符号链接、仅写用户目录，资源缺失或失败时告警并回退系统布局）；在 fcitx4 且 fcitx-rime 可用时，启动前同时把随包 Rime Lua 运行库部署到当前用户 `$XDG_CONFIG_HOME/fcitx/lib`（已有非 T9 部署的同名文件拒绝覆盖；有新部署且 fcitx4 正在运行时经 `fcitx-remote -e` 后 `fcitx -d` 重启，失败仅告警；fcitx5 跳过）；当用户设置了 `$XDG_CONFIG_HOME/t9linux/onboard-background.png` 时，在 Onboard 的键盘窗口内按圆角键盘区域绘制背景图，键帽仍由 Onboard 绘制在最上层；非法/损坏/异常时向 stderr 警告并回退到系统 `onboard`；不监听、不拦截、不合成任何键盘事件 |
| Onboard 用户布局 | `linux/resources/onboard/xiaobai-t9.{onboard,svg}` | 安装到 `$XDG_DATA_HOME/onboard/layouts/` 的 T9 屏幕键盘布局与配套 SVG（380×413，32 键：工具栏 `settings`/`move`/`hide`、顶部 `1`–`9` 候选行、九宫格/方向键区与确认键）；由安装器安装到该目录，`t9-onboard` 启动前也会自动部署 |
| Debian 打包与 `/opt/apps` 布局 | `debian/`、`linux/scripts/stage-apps-layout.sh` | 包名 `cn.org.huansoft.xiaobai-t9-ime`，应用根 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime`；`entries/applications` 3 个 `.desktop`（installer/settings 的 `Exec` 改写为绝对路径 `/opt/apps/<appid>/files/bin/t9-*`，keyboard 为 `t9-onboard --layout xiaobai-t9 --size 380x413`）、`entries/icons` 3 个 SVG；`files/` 含二进制、`libt9linux.a`、头文件、随包 fcitx4 Rime Lua 运行库（`files/lib/t9linux/rime-lua/`）、方案/Onboard 资源、4 个 `.qm` 与 `files/share` 下的桌面入口/图标副本；`debian/links` 将 3 个桌面入口与 3 个图标分别软链到 `/usr/share/applications/` 与 `/usr/share/icons/hicolor/scalable/apps/` 供 Deepin 25/UOS 20 启动台发现；无 setuid；说明见 [`docs/packaging.md`](docs/packaging.md) |
| 构建与测试 | `linux/scripts/build.sh`、`linux/tests/`、`linux/settings/tests/`、`linux/installer/tests/` | 双工具链兼容 CMake 工程（C++17、CMake ≥ 3.16）；28 项 CTest（核心库/资源/包装器 17 项、控制中心 8 项、安装器 3 项；本轮主树/Deepin 25 7220 checks，UOS 20 原机 7329 checks，含 `tst_window_platform` 42），含单元、离屏 GUI、i18n、安装树、皮肤、托盘、Onboard 包装器、Rime Lua 运行库与端到端契约测试；本轮逐项计数见 [`docs/verification.md`](docs/verification.md) §17 |
| 文档与截图 | `docs/`、`docs/images/` | 环境与方案审计、工具映射、构建与验证报告；9 张 GUI 截图（安装器 4 张 940×760、控制中心 5 张 1000×780；主树 2026-12-24 由 t7 以 `.tmp/t20-build` 在 Deepin 25 真桌面（DXCB）+ 隔离夹具重拍，UOS 20 工作树同批以 t3 真桌面重拍，哈希见 `docs/verification.md` §3.5、§13.2–§13.3） |

上游 Windows 参考副本以审计期间临时只读副本 `.tmp/upstreams/xiaobai-t9` 为对照（`.tmp/` 已被 `.gitignore` 忽略，不参与构建、运行或测试，上游 Windows 目录保持不动；该临时路径已清理，仅保留 `.tmp/upstream-xiaobai-t9-LICENSE.txt` 与 `.tmp/upstream-xiaobai-t9-README.md` 供核对）；仓库构建与运行不依赖该副本。`scheme/` 的来源与重建决策见 [`docs/rime-audit.md`](docs/rime-audit.md) 与 [`scheme/README.md`](scheme/README.md)。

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

- 安装服务先在事务中写入并备份原文件（提交前保持原子性），提交后再在 `XdgPaths::deployLockFilePath()`（`$XDG_STATE_HOME/t9linux/deploy.lock`）的跨进程/跨线程 `DeployMutex` 保护下完成 `rime_deployer` 部署与输入法重载；**写后部署/重载失败不自动回滚已提交文件**，`out.ok=false`，结果文案区分“已保存/未生效”并提示可重试或手动重启 fcitx（卸载按事务记录恢复原文件）。同批“应用设置 + 部署 + 重载”在 fcitx4 下采用停止→等待守护进程退出→部署→重启，不再另发 `-r` 引发二次重建；独立重载按钮仍走 `runReload()`。安装器负责安装生命周期，安装完成后通过“打开控制中心”移交日常使用与个性化。
- Rime 方案启用按共享目录实际存在 `<id>.schema.yaml` 生成/合并**显式 `schema_list`**写入用户目录 `default.custom.yaml`（保留可用共享项、用户可用项与注释/其它 patch 键，确保 `xiaobai_simp`，幂等；**从不改写系统共享 `default.yaml` 或 `/usr/share/rime-data` 下任何文件**；共享 `default.yaml` 不可解析时回退旧 `schema_list/+` 追加行为），`xiaobai_simp.custom.yaml` 只做 custom patch。
- `t9-settings` 复用同一核心库：状态概览提供环境/方案/Onboard 状态与操作（打开部署安装器、启用方案、重新部署、重载/启动 fcitx、启动 Onboard、切换 `rime` 输入法、设为默认 Onboard 布局、刷新）；T9 设置页完整受管键见下；皮肤页管理 fcitx5 classicui 用户级主题（4 个内置预设与系统/用户主题、`DStyledItemDelegate` 列表、应用/副本/删除/重置/保存编辑、10 项颜色编辑（`DLineEdit` 十六进制 + `DColorDialog` + 重置，预编辑高亮预览）、8 组图片、离线预览、`.t9skin` 导入导出、外部变更冲突确认与 `ReloadAddonConfig("classicui")` 重载）并在同页设置软键盘背景；诊断页离线 21 项 / 在线 23 项只读检查与 7 项修复（含“部署 Rime Lua 运行库”）；内置托盘与主窗口同进程。
- T9 设置页（完整）读取/写入 `xiaobai_simp.custom.yaml`：选词记忆 `xiaobai/learning`、短语组合 `xiaobai/combine`、编码提示 `translator/spelling_hints`（99/0）、超四字联想 `custom_phrase/enable_completion`、emoji `xiaobai/emoji`、颜文字 `xiaobai/kaomoji`、19 组模糊音（`speller/algebra` 整表）、7 键分隔/筛选与多一码（`speller/algebra`+`speller/delimiter`）、方向键光标/翻页（`key_binder/bindings` 整表）；`default.custom.yaml` 的 `menu/page_size`（1–9，默认 9）；以及 `bmzs.txt` 数字/拼音编码展示。合并保留用户其他 patch 键；应用前校验，事务化写入后重新部署 Rime 并重载 fcitx，失败时保留已保存配置并明确提示“已保存/未生效，可重试或手动重启 fcitx”；恢复默认只回退受管键，且仅当未成功部署/重载时才追加“恢复后的值在下次部署/重载 fcitx 后生效”提示；离线只读。联想提示（predictor）、输入码提示、候选大小、候选方向在 Linux 无对应能力，只做说明（不写无效 patch）；语音为范围外。
- 软键盘背景：控制中心校验 PNG（≤2 MiB、单边 ≤4096 像素、仅常规文件、不跟随符号链接）并原子写入 `$XDG_CONFIG_HOME/t9linux/onboard-background.png`；`t9-onboard` 按同一规则读取并在 Onboard 窗口内绘制，清除背景后行为等价于系统 `onboard`，没有背景时直接透明启动。

输入法框架与用户目录差异（核心库按框架抽象，不硬编码 fcitx5）：

| 项目 | fcitx5（Deepin 25 实测） | fcitx4（UOS 20 最终复验） |
| --- | --- | --- |
| 用户 Rime 目录 | `$XDG_DATA_HOME/fcitx5/rime`（默认 `~/.local/share/fcitx5/rime`） | `$XDG_CONFIG_HOME/fcitx/rime`（默认 `~/.config/fcitx/rime`） |
| fcitx profile | `$XDG_CONFIG_HOME/fcitx5/profile` | `$XDG_CONFIG_HOME/fcitx/profile` |
| 重载 / 切换 / 启动 fcitx | `fcitx5-remote -r` / `fcitx5-remote -s rime` / `fcitx5 -d` | `fcitx-remote -r` / `fcitx-remote -s rime` / `fcitx -d` |
| 运行状态判定 | `fcitx5-remote --check` 退出码与会话总线/进程证据联合判定 | `fcitx-remote` 退出 0 且 stdout 为 `0`/`1`/`2` 均判运行中（`0`=未激活/关闭，非未运行）；仅非 0 退出码判未运行；退出 0 但空/未知输出报无法确认 |
| 检测与自动选择 | 检测安装/rime 插件与运行状态；auto 选择可用框架时优先 fcitx5 | UOS 20 上 auto 选中并仅使用 fcitx4；缺失建议只列 fcitx4 栈包名；主树在 Deepin 25 无 fcitx4 运行环境 |

## 构建

要求：C++17 编译器、CMake ≥ 3.16、Qt（Core/DBus/Widgets/Gui）与 DTK Core/Widgets（按工具链二选一，**不混用**），`python3`（`tst_onboard_wrapper`，缺失时跳过该测试），以及编译翻译用的 `lrelease`（`-DT9_LRELEASE_EXECUTABLE` 可覆盖；`lupdate` 仅在显式 `t9-update-translations` 目标使用）。

```bash
# 默认：自动检测工具链（优先 Qt6/DTK6）→ 构建 → 运行全部 28 项 CTest
linux/scripts/build.sh

# 显式指定主版本与构建目录（Qt 与 DTK 主版本必须一致）
linux/scripts/build.sh --qt 6 --dtk 6 --build-dir linux/build-qt6

# 其它：只配置 / 不测试 / 测试通过后安装到指定前缀
linux/scripts/build.sh --configure-only
linux/scripts/build.sh --no-tests
linux/scripts/build.sh --install "$HOME/.local"
```

- CMake 工程按 DTK 官方兼容模板同时支持 **Qt6 + DTK6**（`Qt6::Core`/`Qt6::DBus` + `Dtk6::Core`，回退 `Dtk::Core`）与 **Qt5 + DTK5**（`Qt5::Core`/`Qt5::DBus` + `Dtk::Core`）；两端主版本不一致时配置直接报错。Qt6/DTK6 在 Deepin 25 全量验证（本轮最终字节 28 项 CTest、7220 checks，见 `docs/verification.md` §17；alpha1-3 7054 checks 等历史计数见 §16.2）；Qt5/DTK5 在 UOS 20 原机 172.16.83.128（`.tmp/uos-v20` 工作树）完成 Qt5/DTK5 Ninja `TRANSLATIONS=ON` 干净构建并通过 28 项 CTest（本轮 7329 checks，见 `docs/verification.md` §17；alpha1-3 7215 checks 等历史计数见 §3.1、§16.2）；主树 `linux/settings` 依赖 DTK 6 Widgets 时的构建边界见 [`docs/verification.md`](docs/verification.md)。
- 构建目录只允许 `linux/build*` 或项目根 `.tmp/` 下；构建与测试不写源码树、不写系统目录。
- 受限沙箱中可通过 `T9_CMAKE`、`T9_CTEST`、`T9_CMAKE_ARGS_FILE`（逐行 CMake 参数，含编译器与 `T9_TEST_RUNNER`）调用宿主 rootfs 工具链，详见 [`docs/core-library.md`](docs/core-library.md)。
- 安装规则安装静态库 `libt9linux.a`、公共头文件、CMake 包配置（`t9linux::t9linux`）、`t9-installer` / `t9-settings` / `t9-onboard` 到 `<prefix>/bin`，`${CMAKE_INSTALL_DATADIR}/t9linux/{scheme,onboard}` 方案与 Onboard 资源、`${CMAKE_INSTALL_LIBDIR}/t9linux/rime-lua/` 随包 Rime Lua 运行库、`${CMAKE_INSTALL_DATADIR}/t9linux/i18n/` 4 个 `.qm`（`T9_BUILD_TRANSLATIONS=ON` 时）、`${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps/` 3 个应用 SVG 与 `${CMAKE_INSTALL_DATADIR}/applications/` 3 个桌面入口（默认 `share/`；安装器/控制中心的 `.desktop` 仍为相对 `Exec=t9-*`，软键盘入口为 `t9-onboard --layout xiaobai-t9 --size 380x413`）。`/opt/apps` 打包布局由 `linux/scripts/stage-apps-layout.sh` 生成，见 [`docs/packaging.md`](docs/packaging.md)。安装后的安装器只按 `<appDir>/../share/t9linux/{scheme,onboard}` 相对前缀发现资源，也可用 `--scheme-dir`/`--resources-dir` 或 `T9_INSTALLER_SCHEME_DIR`/`T9_INSTALLER_RESOURCES_DIR` 指定；**不搜索 cwd 或源码树**。`T9_BUILD_SETTINGS`、`T9_BUILD_INSTALLER`、`T9_BUILD_TESTS`、`T9_BUILD_TRANSLATIONS` 选项默认开启，仅按需构建对应子目录。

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

- 安装器：DTK 原生主界面（`DMainWindow`、`window_chrome::configureTitlebar` 统一标题栏（标题/图标/菜单键，仅 DXCB 或 offscreen/minimal 退出嵌入）/`DTabBar` 4 页签：环境检查 / 安装 / 卸载与回滚 / 诊断日志，`DListView`+`DStandardItem`+`DStyledItemDelegate` 诊断与事务列表、`DTextEdit` 诊断日志、`DFrame` 安装选项面板、`DDrawer` 高级选项（标题 `DCommandLinkButton`、6 个 `DSwitchButton`）、`DSuggestButton`/`DWarningButton`；默认 940×760，安装页 `QScrollArea` 可滚动，空事务/空列表有居中提示，无自定义 QSS，中英文 i18n 与应用图标）；环境检查（就绪环境 17 项，随环境条件增减）；事务式安装（备份、提交前原子写入、写后部署/重载失败不自动回滚、卸载恢复）；`default.custom.yaml` 安全合并与按 librime 版本生成数字键绑定（librime 1.4.0 无 `send_sequence`，退化为 `{accept: N, send: N, when: always}`）；fcitx profile 合并启用 `rime` 并设为默认；调用 `rime_deployer --build <用户目录> <共享数据目录>` 部署；运行中重载；Onboard 布局安装与随包 Rime Lua 运行库部署；fcitx5/fcitx4 检测与缺失依赖建议（UOS 上仅 fcitx4 栈），只构造 `pkexec` 安装命令，需用户显式确认后才执行；离屏截图与自检；桌面入口 `StartupWMClass=t9-installer` 精确匹配。安装器仅负责安装生命周期，安装完成后通过“打开控制中心”移交 T9 设置/皮肤/运行期控制。
- 控制中心：`window_chrome::configureTitlebar` 统一标题栏（同安装器；普通 `xcb` 保持默认嵌入避免 WM 叠加标题栏）；状态概览与操作按钮（含“打开部署安装器”）；完整 T9 设置页（全部受管键，见上；19 个模糊音开关等使用 `DSwitchButton` + `DLabel` 标题与“已开启/已关闭”可见状态标签）；皮肤页与软键盘背景（`DStyledItemDelegate` 主题列表、10 项颜色编辑与图片组、`DColorDialog`、`DFileDialog`、预编辑离线预览）；诊断与修复（离线 21 项 / 在线 23 项，`DStyledItemDelegate` 按级别着色，7 个修复动作，二次确认）；关于页（版本、应用身份、Qt/DTK、数据目录与安全边界；项目官网/上游仓库短标签链接）；离线只读禁用写入与外部命令；离屏截图 `--page status|t9|skin|diagnose|about`；内置 SNI + DBusMenu 托盘（打开控制中心、启动/显示/隐藏/切换 Onboard、退出），无会话总线/无 Watcher/无宿主时静默降级。
- 公共核心库：XDG/HOME 路径与 `T9_SYSROOT` 映射、框架抽象（fcitx5/fcitx4，UOS 优先并仅使用 fcitx4）、环境探测（DTK/Qt、librime 及 Lua/octagram 插件、`rime_deployer`、fcitx、onboard、pkexec 与包管理器）、Rime custom patch 合并、profile 合并、事务文件、Rime 部署命令、fcitx 控制命令、Onboard 布局发现/启动/D-Bus 显隐封装、依赖命令构造。
- 公共基础与国际化：`t9::app_identity` 统一应用 AppID/桌面入口/图标/显示名（三套入口 `<appid>.{installer,settings,keyboard}`；三套 `.desktop` 的 `StartupWMClass` 分别为 `t9-installer`/`t9-onboard`/`t9-settings`，与 `app_identity.cpp` 精确一致；图标先按 `<appDir>/../share/icons` 主题查找再回退 SVG，见 §13.1），`window_platform`/`window_chrome` 统一 DTK5 DXCB 插件加载（仅 `QT_QPA_PLATFORM` 为空或主平台 `xcb`）与标题栏嵌入策略；控制中心第二实例通过 `QLocalServer` + `fcntl` 文件锁激活已有窗口并退出 0（排除 `--screenshot`/测试入口）；Qt 翻译提取（`t9-update-translations`）与 `lrelease` 编译、运行时 `--lang`/`T9_LANG`/locale 选择并从 `T9_I18N_DIR` 或安装前缀加载 `.qm`；本轮双树 8 份 `.ts` 经 `t9-lupdate`/`t9-lrelease` 同步并补齐 16 条新增文案的 zh_CN/en_US 翻译，0 unfinished / 0 obsolete / 0 空翻译（主树 settings 722 / installer 396，UOS settings 731 / installer 411）；用户可见界面文案使用 `tr()`/UTF-8，单实例激活等 stderr/内部诊断仍为中文 `QStringLiteral`（非翻译范围，见 §17）；三套应用 SVG 图标与 `.desktop` 随安装规则落盘。
- Onboard 与软键盘：32 键 T9 布局（含 9 个候选键与工具栏 `move`）与 SVG 几何一一对应；`t9-onboard` 启动前自动把随包布局部署到用户 `$XDG_DATA_HOME/onboard/layouts/`，读取/绘制用户背景并在无背景或异常时回退到系统 `onboard`；`tst_onboard_background` 覆盖 PNG 校验、原子替换失败保留旧文件、符号链接/超限/目录拒绝、文件 0600 与目录 0700。
- 打包（当前最终版本 `0.1.0.0~alpha1-3`；运行时/`version.h`/`--version` 仍为 `0.1.0.0~alpha1`，为既定设计）：Debian 包 `cn.org.huansoft.xiaobai-t9-ime`（`0.1.0.0~alpha1-3`）与 `/opt/apps/<appid>` 标准布局，`stage-apps-layout.sh` 校验三入口 `Exec`/`Icon`/`X-Deepin-AppID` 并保持幂等；`debian/links` 安装 `/usr/share/applications/` 下 3 个桌面入口软链与 `/usr/share/icons/hicolor/scalable/apps/` 下 3 个图标软链供 Deepin 25/UOS 20 启动台发现；`debian/rules` 以 `override_dh_shlibdeps`（`dh_shlibdeps -Xlib/t9linux/rime-lua`）与 `override_dh_strip --no-automatic-dbgsym -Xlib/t9linux/rime-lua` 排除随包预编译运行库参与 shlibs 依赖与剥离；`.deb` 仅构建于 `.tmp/`，解包校验 `md5sums`、桌面入口、图标、软链、随包 Rime Lua 运行库与二进制可运行（alpha1-3：Deepin 25 12,167,928 字节、UOS 20 12,100,532 字节；详见 [`docs/packaging.md`](docs/packaging.md) §5）；不安装 setuid、不替换系统 Rime 引擎（仅随包 fcitx4 Lua 运行库并按需部署到用户 XDG 目录）。历史 alpha1-2 包（Deepin 25 12,161,568 字节、UOS 20 12,100,996 字节）、alpha1-1 包（Deepin 25 12,151,244 字节、UOS 20 12,086,728 字节）、alpha2 中间包（UOS t11 12,068,040 字节、主树 t18 11,155,128 字节）与 UOS 旧规则 alpha1 包（`t3-old-rules/`）仅作历史记录。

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
- **屏幕键盘**只使用 `onboard` 用户布局 `xiaobai-t9`（安装到 `$XDG_DATA_HOME/onboard/layouts/`），仅由用户主动点击控制中心、托盘或桌面入口启动；`t9-onboard` 包装器负责定位并 `exec` 系统 `onboard`、启动前把随包布局部署到用户 `$XDG_DATA_HOME/onboard/layouts/`、在 fcitx4 + fcitx-rime 环境启动前部署随包 Rime Lua 运行库（新部署且 fcitx4 运行中时重启 fcitx4，失败仅告警）、按用户背景设置在其键盘窗口内绘制背景（不改键帽/按键行为），异常时回退到系统 `onboard`；项目自身不合成或注入按键，不自动启动 onboard。布局顶部候选行的 `1`–`9` 键发送主键盘数字 keysym，由 Rime `key_binder` 在 `has_menu` 时选择候选、无候选时提交数字；原九宫格 `KP_*` 键保持不变。
- **内置托盘**与 `t9-settings` 同进程（不新增第三程序），只通过会话 D-Bus 调用 Onboard 的 `Show`/`Hide`/`ToggleVisible` 与打开控制中心，不使用任何全局热键/键盘钩子。
- **物理小键盘**：在 `NumLock` 开启状态下使用；项目不自动切 NumLock，不影响普通数字键输入。
- **提权边界**：`pkexec` 仅用于用户明确确认后的官方依赖包安装（`--install-deps --yes` 或 GUI 确认框，默认“否”）；构建与安装流程不会自动执行，绝不用于按键映射或写入系统 Rime 配置。
- **写入边界**：只写当前用户 XDG 目录与用户 Rime 目录；`FileTransaction::isProtectedPath` 显式拒绝写入 `/usr/share/rime-data` 及其 sysroot 映射；Onboard 目标固定为 `$XDG_DATA_HOME/onboard/layouts/`，不写 `/usr/share/onboard`。皮肤页只写用户 `classicui.conf`、用户主题目录与 `onboard-background.png`；`t9-onboard` 只读用户背景文件，仅在启动前把随包布局原子写入用户 `$XDG_DATA_HOME/onboard/layouts/`（拒绝符号链接/非普通文件）；随包 Rime Lua 运行库仅写入用户 `$XDG_CONFIG_HOME/fcitx/lib` 与部署标记 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json`，不替换系统库。测试夹具中的 `T9_SYSROOT` 只读映射，不改宿主。
- 安全扫描结果与命中说明见 [`docs/verification.md`](docs/verification.md)：实现/脚本无禁止调用或设备读取；文档与测试中仅见否定性说明与自然语言词条。

## 兼容性矩阵

| 范围 | 环境 / 组件 | 状态 | 说明 |
| --- | --- | --- | --- |
| 构建与全部测试（主树） | Deepin 25、x86_64、Qt 6.8.0、DTK 6.7.52、glibc 2.38 | **已验证（本轮 t27）** | 当前最终版本 `0.1.0.0~alpha1-3`（运行时 `0.1.0.0~alpha1`）；`.tmp/uos-control-center-audit/verify/deepin-build-fc03-r3` 全新 Unix Makefiles/Qt6/DTK6 `TRANSLATIONS=ON` 构建退出 0；CTest **28/28 通过（7220 checks，C++ 6956 + wrapper 264）**，DTK Chameleon 样式；Deepin 25 真桌面实测单条 DTK 标题栏（图标/居中标题/关于·退出菜单/窗口按钮）、设置五页与侧栏、安装器四页与 6 开关高级选项；含离屏 GUI、i18n、皮肤、托盘、Onboard 包装器、Rime Lua 运行库、打包布局与端到端契约测试；alpha1-3 `.deb` 见 [`docs/packaging.md`](docs/packaging.md) §5；见 [`docs/verification.md`](docs/verification.md) §17（历史 alpha1-3 7054 checks 见 §16） |
| UOS 20 原机（`.tmp/uos-v20` 工作树，未提交） | UOS Desktop 20 Professional（uos-PC，172.16.83.128）、x86_64、Qt 5.11.3、DTK 5.6.x、glibc 2.28、fcitx 4.2.9 + fcitx-rime 0.3.2、librime 1.4.0、onboard 1.4.1 | **已验证（本轮 t26）** | 当前最终版本 `0.1.0.0~alpha1-3`（运行时 `0.1.0.0~alpha1`）；原机 Qt5/DTK5 Ninja `TRANSLATIONS=ON` 干净构建 127/127 目标；CTest **28/28**（**7329 checks**，C++ 7065 + wrapper 264；显式传入会话 D-Bus 地址后稳定通过）；真实 DDE `/usr/bin/fcitx -d 2` + `/usr/bin/fcitx-remote` status 1/exit 0、`fcitx-remote -r` exit 0；PATH 前置 status0 夹具复现工单 `exit 0 + stdout=0`，真实 Rime 配置哈希前后不变（§16.3）；本轮真桌面验收：F-C08 对比度 5.57–19.77:1（**历史 F1 已消除**）、F-C13 第二实例激活并退出 0、F-C14 `WM_CLASS` 精确匹配、F-C03 安装器按 librime 版本适配用户 schema 模板与受管 `xiaobai_simp.custom.yaml`（1.4.0 均 10 条 `send:N`、0 条 `send_sequence`，零 invalid key binding）；1.25× 通过，深色未验证（DTK 5.6.x `themeType` 恒 Light），1.5× 未测；随包 Rime Lua 运行库实机通过；alpha1-3 `.deb`（t3）为 12,100,532 字节（SHA-256 `f6e0c206…0daf`），仅作历史包记录、本轮未重打包；未执行真实安装/卸载，仅按 fcitx4 栈验收（未安装/测试/提示 fcitx5），边界见 §7、§8、§13.3、§15、§16、§17 |
| Rime 方案部署与输入探针 | 宿主 rootfs 的 `rime_deployer`、librime 1.17.0、`librime-plugin-lua` | **已验证** | 方案受管键改动逐项隔离部署 + keysym 探针（`docs/rime-audit.md` §7.4）；完整安装/卸载历史 E2E 见 `docs/verification.md`（当时 19 个方案负载；当前 21 个） |
| fcitx5 用户目录与 profile | Deepin 25（fcitx5 已安装但验证时未运行） | **部分验证** | 用户目录/profile 合并、启用方案、部署、卸载恢复已验证；真实运行中的 `fcitx5-remote -r` 重载与桌面选词未验证（重载按设计跳过） |
| fcitx4（`$XDG_CONFIG_HOME/fcitx/rime`、`fcitx/profile`） | UOS 20 原机 172.16.83.128（fcitx 4.2.9 + fcitx-rime） | **已验证（UOS 20 原机运行状态、重载与只读检查）** | 真实 DDE 拉起 `/usr/bin/fcitx -d 2`，`fcitx-remote` 退出 0 且输出 `0`/`1`/`2` 均判运行中（`0`=未激活/关闭，非未运行），仅非 0 退出码判未运行；`fcitx-remote -r` 重载退出 0 且真实 Rime 配置哈希不变；status0 夹具精确复现控制中心误判现场，`t9-installer --check --json` framework pass；真实桌面键入/切换未实机验收；主树 Deepin 25 无 fcitx4 运行环境，路径/命令/profile 由单元测试覆盖，见 `docs/verification.md` §16.1、§16.3 |
| Qt5 / DTK5 工具链 | UOS 20 原机 172.16.83.128（Qt 5.11.3、DTK 5.6.x） | **已验证（UOS 20）/主树默认 Qt6** | UOS 20 `T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON` 干净构建与 28 项 CTest（本轮 7329 checks）通过；主树保留 Qt5/Qt6 与 DTK5/DTK6 不混用兼容，Qt6/DTK6 全量验证（本轮 7220 checks） |
| glibc ≤ 2.28 | UOS 20（glibc 2.28） | **已验证（UOS 20）** | 源码避免 `std::filesystem`、`statx`、`copy_file_range` 等新接口；UOS 20 最终构建、测试与运行验证通过 |
| 双标题栏/图标解析（t17）与窗口身份 | DTK6（Deepin 25）与 DTK5（UOS 20） | **已验证（真桌面）** | 统一 `window_platform`/`window_chrome`：DTK5 仅当 `QT_QPA_PLATFORM` 空或主平台 `xcb` 时 `loadDXcbPlugin()`，`setEmbedMode(false)` 仅 DXCB/offscreen/minimal，菜单键可见（关于/退出）；图标前缀主题→SVG 回退；`tst_window_platform` 42；两真桌面仅一条 DTK 标题栏；3 个 `.desktop` 的 `StartupWMClass` 与 `app_identity` 精确匹配（UOS `WM_CLASS(STRING) = "t9-installer", "t9-installer"` / `"t9-settings", "t9-settings"`，dock 无 `Get icon faild`）；UOS 浅色文字可读性 F1 已由 F-C08 消除；详见 §13.1–§13.3、§17 |
| Onboard 用户布局 | 宿主 rootfs 的 onboard 1.4.1.1-deepin9；UOS onboard 1.4.1.23 | **部分验证** | 布局写入/发现/卸载恢复、启动命令与 `gsettings` 设置命令构造、`LayoutLoaderSVG` 隔离加载（32 键/32 SVG 几何）、`t9-onboard` 启动前自动部署到用户 XDG（t10）已验证；UOS 真桌面已加载用户布局并验证 `move` 拖动；真实桌面弹窗渲染、点击输入与 `gsettings` 持久化未验证 |
| 软键盘背景（`t9-onboard`） | `tst_onboard_wrapper` 与 `tst_onboard_background` | **部分验证** | 包装器参数透传、真实 onboard 查找、背景校验/绘制逻辑与回退由测试覆盖；真实桌面 Onboard 窗口内的背景绘制效果未实机验收 |
| 皮肤与托盘 | fcitx5 classicui / SNI 会话 | **部分验证** | 皮肤事务/预览/导入导出/图片与背景单元测试通过，UOS 真桌面已核验皮肤页 UI；托盘在私有 `dbus-daemon` 下验证 SNI/DBusMenu/Watcher 状态；真实 fcitx5 重载与真实桌面托盘宿主未验收 |
| 依赖安装 | `pkexec` + 包管理器 | **仅命令构造** | 校验、建议包与命令构造有测试；未实际执行 pkexec/包管理器（需用户确认，不得擅改宿主）；UOS 真实 `--check` 仅只读 |
| Debian 打包 | Deepin 25 chroot、UOS 20 原机、dpkg-buildpackage | **已验证（构建/解包校验，alpha1-3）** | 最终 `0.1.0.0~alpha1-3` 包：Deepin 25 12,167,928 字节（SHA-256 `14dec235…b26f0`，t4，Version/Architecture/6 软链/4 QM/3 二进制/Depends 无 UOS-only 依赖）、UOS 20 12,100,532 字节（SHA-256 `f6e0c206…0daf`，t3，原机构建+校验 6/6）；均含 6 条 `/usr/share` 软链与随包 Rime Lua 运行库、`--version` 输出 `0.1.0.0~alpha1`（既定设计）；`debian/rules` 以 `override_dh_shlibdeps`/`override_dh_strip` 排除 `lib/t9linux/rime-lua` 参与 shlibs 与剥离（两树 rules/links 哈希未变）；历史 alpha1-2/alpha1-1/alpha2/t3 旧规则包仅历史；本机无 lintian，未做 lintian 检查；未在真实系统安装包 |

## Windows 配套工具重构映射

| 上游 Windows 工具 | Linux 落点 | 说明 |
| --- | --- | --- |
| `t9keyboard` | `onboard` 用户布局 + `t9-onboard` 包装器 + 控制中心启动 + 内置托盘显隐 | 九宫格 T9 屏幕键盘（`xiaobai-t9.onboard` + SVG，32 键含候选行与 `move`）；启动前自动部署到用户 XDG 布局目录；不做键盘钩子、悬浮窗、Win+Space；显隐经 Onboard D-Bus，不监听键盘事件 |
| `numkeyboard` | Rime `key_binder`（`KP_*`）+ Onboard 适配 | 小键盘 NumLock 下的 `KP_*` 映射与翻页/退格/确认；不做硬件改键、长按/三击语音或自启提权 |
| `t9configui` | `t9-settings` 控制中心 T9 设置页 | 全部受管键（选词记忆、短语组合、编码提示、编码展示、候选数量、超四字联想、emoji、颜文字、19 组模糊音、7 键分隔/筛选、方向键光标/翻页、多一码）与恢复默认；外观类不照搬，联想提示只说明 |
| `helpme` | 控制中心“诊断与修复” | 离线 21 项 / 在线 23 项只读诊断 + 7 项修复动作（含“部署 Rime Lua 运行库”）；不迁移 Win+Space 监听、鼠标覆盖层与按键模拟 |
| `t9s2t`（语音） | 范围外 | 依赖 Windows 录音/键盘注入链路与在线模型，不迁移 |
| `ceui` | 不迁移 | 上游源码仅枚举 Windows 键盘布局（并非候选窗）；Linux 候选界面由 fcitx5 classicui 提供 |
| `t9skin` | 控制中心“皮肤”页 | 管理 fcitx5 classicui 用户级主题与 Onboard 背景图；不迁移 Weasel 皮肤编辑器与 `weasel.yaml` 键名 |
| Weasel 本体 / `install.nsi` | 不迁移 | 使用系统已有 fcitx5/fcitx 与 fcitx5-rime；仅保留方案与用户级配置；Debian 打包见 `docs/packaging.md` |

逐项依据与接口实测见 [`docs/tool-mapping.md`](docs/tool-mapping.md)。

## 测试与验证证据

```bash
# 构建并运行全部 28 项测试
linux/scripts/build.sh
# 或对已有构建目录
ctest --test-dir linux/build --output-on-failure
```

- **当前 UOS 控制中心全量审计修复与双端最终验证（t1–t27，2026-12-27/28，`.tmp/uos-control-center-audit/`）**：核心/服务层与 UI/桌面层双树同步修复（F-C01..F-C15 / F-01..F-07），翻译同步后 8 份 `.ts` 0 unfinished/obsolete/空译；主树/Deepin 25 全新 Unix Makefiles + `TRANSLATIONS=ON` 构建与全量 CTest **28/28（7220 checks：C++ 6956 + wrapper 264）**，UOS 原机 172.16.83.128 Qt5/DTK5 Ninja `TRANSLATIONS=ON` 构建 127/127 目标、全量 CTest **28/28（7329 checks：C++ 7065 + wrapper 264）**；真桌面确认 F-C08 对比度 5.57–19.77:1（F1 消除）、F-C13 双实例激活退出 0、F-C14 `WM_CLASS` 精确匹配、F-C03 安装器按 librime 版本适配用户 schema 模板与受管 `xiaobai_simp.custom.yaml`（1.4.0 均 10 条 `send:N`、0 条 `send_sequence`，零 invalid key binding）；报告 `.tmp/uos-control-center-audit/verify/{deepin/final-report-after-fc03-r3.md,uos/final-report-after-fc03.md}` 与 `impl/{core,ui,translations}/report.md`，详见 [`docs/verification.md`](docs/verification.md) §17。
- 历史 alpha1-3 fcitx4 运行状态修复与验证（t1/t3/t4，2026-12-26，`.tmp/fcitx4-fix/`）：双树 `FcitxController::isRunning` fcitx4 分支按真实 `fcitx-remote` 语义判定（退出 0 且 stdout `0`/`1`/`2` 均运行中，`0`=未激活/关闭；仅非 0 退出码未运行；退出 0 但空/未知输出报无法确认）。主树/Deepin 25 全新构建 + 全量 CTest **28/28（7054 checks：C++ 6790 + wrapper 264）**；UOS 原机 172.16.83.128 Qt5/DTK5 Ninja `TRANSLATIONS=ON` 全量 CTest **28/28（7215 checks：C++ 6951 + wrapper 264）**；真实 DDE fcitx4 status 1/exit 0 + `fcitx-remote -r` exit 0、status0 夹具复现工单现场（探针 `fcitx4_isRunning=true`、`t9-installer --check --json` framework pass、真实 Rime 配置哈希未变）；alpha1-3 `.deb`：Deepin 25 12,167,928 B（`14dec235…b26f0`，`verify-deepin.sh` 14 断言通过）、UOS 20 12,100,532 B（`f6e0c206…0daf`，`verify-uos.sh` 6/6）；报告 `.tmp/fcitx4-fix/{impl,uos,deepin}/report.md`，详见 [`docs/verification.md`](docs/verification.md) §16。
- 历史 alpha1-2 Rime 部署修复与验证（t1/t3/t4/t9/t11/t12，2026-12-25，`.tmp/t0-uos-rime/`）：主树 28/28（7028 checks）、UOS 20 原机（当时 192.168.4.14）28/28（7189 checks）；Rime 部署事务全链路验证（缺失态 `--check` 报 4 缺失 schema + 3 缺失包、官方源 apt 仅新增 `librime-data-bopomofo/cangjie5/terra-pinyin`、`rime_deployer --build` exit 0、`bopomofo_tw` 由 `librime-data-bopomofo` 包落地、已有配置保留注释/额外键/移除 `schema_list/+`、幂等与 `--force` 语义）；alpha1-2 `.deb`：Deepin 25 12,161,568 B（`f04aa556…9b5e4d`）、UOS 20 12,100,996 B（`53200a12…41b97`）；详见 [`docs/verification.md`](docs/verification.md) §15、[`docs/packaging.md`](docs/packaging.md) §5。
- 历史主树 t17 收尾（t1/t2/t4，2026-12-24，`.tmp/t20-build`）：干净构建退出 0（4 条既有告警）；全量 CTest **28/28 通过（6885 checks，11.64–12.01 s）**，0 失败；Deepin 25 真桌面实测 `t9-settings`/`t9-installer` 单条 DTK 标题栏（图标、居中标题、关于/退出菜单、窗口按钮）、设置原生侧栏五页与隐显、安装器四页+高级选项 6 开关；`t9-installer --self-test` 通过；t7 复核后以真桌面（DXCB）重拍 9 张交付截图并目检，逐项见 [`docs/verification.md`](docs/verification.md) §3、§13.2。
- 历史 alpha1-1 打包验收（t1/t2/t6/t7/t8，2026-12-24，已被 alpha1-2 取代）：两树版本、测试断言与文档统一为 `0.1.0.0~alpha1-1`（保留 `debian/links` 6 条软链与 t17 双标题栏、t11 R8 修复）；T1 双树 CTest **28/28**（主树 6885 checks、UOS 7056 checks）；T6 `verify_final` **289 PASS / 0 FAIL**；t12 独立复审 4 轮 verdict=pass（R8 已关闭）。历史包：`.tmp/package-alpha1/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-1_amd64.deb`（12,151,244 字节，SHA-256 `bfb238ba…b2e657`，11 组校验全 PASS，含 74/74 `md5sums`）与 `.tmp/package-alpha1/uos/...deb`（12,086,728 字节，SHA-256 `4bec3dc6…d932375`，本地 255 PASS / 0 FAIL、远端 98 PASS / 0 FAIL）。`debian/rules` 的 `override_dh_shlibdeps: dh_shlibdeps -Xlib/t9linux/rime-lua`（sha256 `e31999…c94661`）沿用至 alpha1-3；UOS 最终 Depends 仅 Qt5/DTK5 栈（历史 t3 旧规则包混入的 boost/glog/leveldb 等已消除）；`desktop-file-validate` 6 份退出 0；`--version` 输出 `t9-installer 0.1.0.0~alpha1（Qt 6 / DTK 6 (6.7.52)）`、`（Qt 5 / DTK 5 (5.6.16)）` 与 `t9-settings 0.1.0.0~alpha1`；详见 [`docs/packaging.md`](docs/packaging.md) §5。
- 主树历史终验（t5，2026-12-23，`.tmp/t5-deepin-build`）：全量 CTest 27 项通过（6843 checks），0 失败；9 张交付截图用当时最终代码重生成并目检，`DApplication` 下 `style=chameleon`；已被 t17 收尾结果取代，见 [`docs/verification.md`](docs/verification.md) §12。
- 翻译同步（本轮实测见 §17）：主树 `t9-settings` 722 条 ×2、`t9-installer` 396 条 ×2，UOS 工作树 731 ×2 / 411 ×2，8 份 `.ts` 均 0 unfinished / 0 obsolete / 0 空翻译、既有译文 0 丢失；本轮 16 条新增文案补齐 zh_CN/en_US，`t9-lupdate` 二次同步 0 新增/0 删除且哈希不变，`t9-lrelease` 8 份全部退出 0，`tst_i18n` 105 checks 通过；报告与日志 `.tmp/uos-control-center-audit/impl/translations/report.md`；历史 alpha1-3 计数见 §3.3、§16.5。
- 隔离夹具（`.tmp/t8-doc` 等）：`t9-installer --install --yes` 事务写入 25 个路径（21 个方案负载 + `default.custom.yaml` + fcitx5 profile + 2 个 Onboard 布局）；安装器截图显示“方案源文件…`文件数: 21`”；控制中心 `--offline --screenshot` 生成离线只读截图。
- 历史 UOS 20 t17 收尾（t1/t3/t4，2026-12-24，`.tmp/uos-v20` 与真桌面，已被 alpha1-2 取代）：远端 `~/t9-uos/t20-build` 干净构建 127/127 步，CTest **28/28（7056 checks，13.41–14.04 s）**；真桌面 DXCB extents `1,1,1,1`、单条 DTK 标题栏与图标/居中标题/菜单/窗口按钮正常；控制中心五页与安装器四页（含高级选项展开）正常；9 张截图重拍；1.25× 通过，深色未验证、1.5× 未测；已知 F1 见兼容性矩阵与 `docs/verification.md` §13.3。
- UOS 20 历史复验（t6，2026-12-23，`.tmp/uos-v20` 与真桌面）：Qt5/DTK5 干净构建 123/123 目标，CTest 27 项通过（7014 checks）；当时真桌面核验五页与四页；已被 t17 收尾结果取代，见 [`docs/verification.md`](docs/verification.md) §7。
- 随包 Rime Lua 运行库（t11）：`linux/vendor/rime-lua/` 随 CMake 安装到 `<prefix>/lib/t9linux/rime-lua/`，运行期仅部署到用户 `$XDG_CONFIG_HOME/fcitx/lib`；UOS 实机 probe 验证 emoji/编码提示/选词记忆/短语组合通过，`t9-installer --check` 17 项（通过 9、提醒 4、阻塞 0）；当时重建的 UOS alpha2 `.deb` 12,068,040 字节（SHA-256 `4728eeb1…4264e`）为历史中间包，已由最终 alpha1 包（12,086,728 字节）取代。
- Onboard 布局（t10）：32 键（新增 `move` 工具栏按钮），`t9-onboard` 启动前自动把布局部署到 `$XDG_DATA_HOME/onboard/layouts/`；UOS 真桌面验证拖动 `move` 窗口从 (455,570) 移至 (535,620)（截图 `.tmp/t10-{before,after,verified}.png`）；`tst_onboard_wrapper` 264 checks、`tst_onboard_layout` 1160 checks。
- 许可证（t12）：根目录 `LICENSE` 为 GPLv3 全文，`linux/` 源码与打包脚本统一 `SPDX-License-Identifier: GPL-3.0-or-later`（两个工作树均 109 个文件），详见 [`docs/licensing.md`](docs/licensing.md)。
- 历史记录：t8 集成回归（6257 checks）、t16 最终集成与打包复验、t17 F1 修复（6335 checks）、t18 打包依赖备选与 t19 UOS 同步（6506 checks）见 [`docs/verification.md`](docs/verification.md) §4、§5、§10。
- 分支与基线：主工作树 `wip/t9-linux-polish-20261222-1717` 与 UOS 20 独立工作树 `master-uos-v20`（`.tmp/uos-v20`）均保持开放，未执行 `commit`/`push`/`merge`。

## 截图

![一键部署安装工具 · 环境检查页（隔离 XDG 夹具）](docs/images/installer-page0-check.png)

![控制中心 · 状态概览（--offline 只读截图）](docs/images/settings-status.png)

其余截图：[安装页](docs/images/installer-page1-options.png) · [卸载与回滚页](docs/images/installer-page2-rollback.png) · [诊断日志页](docs/images/installer-page3-diagnostics.png) · [T9 设置页](docs/images/settings-t9.png) · [皮肤页](docs/images/settings-skin.png) · [诊断与修复页](docs/images/settings-diagnose.png) · [关于页](docs/images/settings-about.png)。

> 主树 9 张截图由 t7（2026-12-24，t5 复核修订后重拍）以 `.tmp/t20-build` 最终二进制在 Deepin 25 真桌面（`DISPLAY=:0`、`QT_QPA_PLATFORM='dxcb;xcb'`、`QT_SCALE_FACTOR=0.8`、DTK Chameleon 样式）与隔离 XDG 夹具副本（`.tmp/t17-repair/fixtures/settings-shots` 与 `installer-doc`，复制自 `.tmp/t8-shots3`/`.tmp/t8-doc`）下生成：安装器使用 `T9_SYSROOT=/run/host/rootfs` 与真实 `scheme/` 资源；控制中心 `--offline` 只读回放（截图中“输入法运行状态/Onboard 运行状态”显示“未探测（离线模式）”，未触碰宿主运行态）；两窗口均只有一条 DTK 标题栏，左侧显示应用图标（控制中心绿色、安装器蓝色），标题居中，菜单键与最小化/最大化/关闭按钮可见（CMake 已把 `share/icons` 复制到 `<build>/share/icons`，`app_identity` 经前缀主题→SVG 回退解析图标；离屏平台不绘制标题栏图标/窗口按钮属 `offscreen` 限制，不作为交付图）。UOS 20 工作树同批 9 张由 t3 在真桌面生产前缀下抓取并按窗口几何裁剪（安装页截图为高级选项默认折叠态，运行期另行核验展开；其 `installer-page0-check.png` 为 F1 修复前的历史基线，见其 `docs/verification.md` §3.5、§13.3）。alpha1-2（Rime 部署修复）与 alpha1-3（fcitx4 运行状态判定修复）均不改界面结构，未重拍截图；截图中版本字样与检查项计数以拍摄时版本为准（见 `docs/verification.md` §3.5、§15、§16）。本轮 F-C08 修复后的 UOS 真桌面新截图见 `.tmp/uos-control-center-audit/verify/uos/screenshots/{f-c08-installer-page0.png,f-c13-settings-page0.png}` 与 `docs/verification.md` §17。

## 已知限制与未验证项

- 主树在 **Deepin 25（Qt6/DTK6、fcitx5）** 完成本轮最终字节干净构建、28 项 CTest（7220 checks）、真桌面标题栏/页面核验与 alpha1-3 打包；UOS 20 工作树在 **Qt5/DTK5、fcitx4** 上于原机 **172.16.83.128** 完成本轮全量构建、28 项 CTest（7329 checks）、真桌面 F-C01..F-C15/F-01..F-07 核验，并完成真实 DDE fcitx4 运行状态/重载复核与 status0 夹具复现（§16.3、§17）；alpha1-2 历史真机 Rime 部署事务全链路验证见 §15。UOS 20 未执行真实安装/卸载，真实桌面键入/切换与 Onboard 弹窗/托盘/皮肤重载仍未实机验收；UOS 20 仅按 fcitx4 栈（fcitx 4.2.9 + fcitx-rime）验收，未安装/测试/提示 fcitx5 依赖；边界见 `docs/verification.md` §7、§8、§13.3、§15、§16、§17。
- UOS 20 深色主题未验证（DTK 5.6.16 的 `themeType` 恒为 LightType），1.5× 缩放未测（1.25× 已验证）；Deepin 25 未测高对比主题；两树真桌面标题栏与图标已实测（§13）；离屏平台下标题栏不绘制应用图标与窗口按钮属渲染限制，皮肤页 `DComboBox` 回退箭头颜色受限属预期。
- **历史已知问题 F1（本轮 F-C08 已修复，保留历史记录）**：UOS 20 DTK5 浅色主题下 `DPalette::TextLively` 近白曾导致安装器环境检查页状态列“通过”与结论行可读性极低（原位置 `linux/installer/src/installer_window.cpp:128,859`；详见 `.tmp/t17-verify-uos/report.md` §4、`docs/verification.md` §13.3）。本轮已将双树 7 处 `TextLively` 状态文字改为 `TextTitle`（0 残留）；UOS 真桌面复测对比度 **5.57–19.77:1**（全部 ≥4.5:1），重拍图 `.tmp/uos-control-center-audit/verify/uos/screenshots/f-c08-installer-page0.png`；旧 UOS 截图 `installer-page0-check.png`（`725995071a8a…`）仅作为历史基线保留，不再代表当前行为。
- **F-C03 librime 1.4.0 绑定适配（最终行为，t2/t17/t22/t25/t26）**：上游模板 `scheme/xiaobai_simp.schema.yaml` 保持 10 条 `send_sequence: "{N}{Return}"` 不改；安装器按探测到的 librime 版本在写入用户目录 `xiaobai_simp.schema.yaml` 时适配 `key_binder/bindings`（1.4.0/未知版本精确替换为 10 条 `{accept: N, send: N, when: always}`，≥1.5 逐字节复制），受管 `xiaobai_simp.custom.yaml` 共用 `rimeSupportsSendSequence` 判据生成同样 10 条 `send:N`、0 条 `send_sequence`。UOS 20 librime 1.4.0 真实产品链路（安装器 → 引擎 → 设置应用/幂等/保留其它 patch）零 invalid key binding、数字键 handled=1，但不自动附带 Return（按裁决的降级限制，建议使用小键盘数字键或 Onboard 九宫格输入 T9 编码）；Deepin 25 librime 1.17 保持 `send_sequence` 无回归。已有用户 `custom.yaml` 在应用设置时按版本重写受管绑定并保留其它 patch 键；既有用户 schema 模板随安装器按版本覆写适配（事务内按 `::stat().st_mode & 0777` 保留权限，0444 只读目标可写并还原）。详见 `docs/verification.md` §17.3 与 `.tmp/uos-control-center-audit/verify/uos/final-report-after-fc03.md` §3。
- **国际化边界**：用户可见界面文案使用 `tr()` 并已双树同步；单实例激活等命令行/内部诊断信息（如 `linux/settings/src/settings_instance_activation.h:134,153-154,163` 及既有中文 `QStringLiteral`）仍为中文非翻译字符串，不应描述为已国际化，详见 `.tmp/uos-control-center-audit/captain-ruling-i18n.md` 与 `docs/verification.md` §17。
- 真实桌面会话中的 fcitx5 运行态重载（`fcitx5-remote -r`）、桌面输入选词与输入法切换未验证（验证时 fcitx5 未运行，重载按设计跳过）。
- Onboard 在真实桌面中的弹窗渲染、点击键盘输入与 `gsettings` 默认布局持久化未实机验收（UOS 真桌面已验证加载用户布局与 `move` 拖动）；`t9-onboard` 背景在真实 Onboard 窗口内的绘制效果未实机验收；在控制中心内选择其他 Onboard 布局由 Onboard 自身界面负责。
- 皮肤页真实 fcitx5 重载（`ReloadAddonConfig("classicui")`）生效与主题在真实桌面的渲染未实机验收（UOS 真桌面仅核验皮肤页界面）；托盘在真实桌面宿主中的行为仅经私有 `dbus-daemon` 验证。
- 依赖安装路径未实际执行 `pkexec`；建议包名为 Debian/Deepin/UOS 系命名，命令构造支持 `apt-get`/`apt`/`dnf`/`yum`，其他发行版包名未验证。
- Debian 包未做 lintian（本机无 lintian）与真实系统安装/卸载实测；最终 `0.1.0.0~alpha1-3` 两个包（Deepin 25、UOS 20）均只做解包校验、元数据核验与隔离运行时探针，未在真实系统安装/卸载；历史 alpha1-2/alpha1-1/alpha2 包与 UOS t3 旧规则包仅保留为历史记录；`/opt/apps` 布局、6 条软链与校验详情见 [`docs/packaging.md`](docs/packaging.md) §5。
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
| [`docs/licensing.md`](docs/licensing.md) | 许可证选择、上游/第三方许可与随包 Rime Lua 运行库归属 |
| [`docs/packaging.md`](docs/packaging.md) | Debian 打包、`/opt/apps` 标准布局、依赖边界与构建核验 |
| [`scheme/README.md`](scheme/README.md) | Rime 方案负载清单、来源、重建与隔离验证记录 |

## 第三方许可与上游归属

- **上游项目**：[小白T9输入法](https://github.com/xiaobai9978/xiaobai-t9)（官网 <https://t9.xiaobai.pro/>），基于 Rime / 小狼毫（Weasel）深度定制，许可证为 **GNU GPL v3**（`LICENSE.txt`）。其本地参考副本原位于 `.tmp/upstreams/xiaobai-t9`（历史临时路径，已清理；已忽略、不随仓库分发、不参与构建，仅保留 `.tmp/upstream-xiaobai-t9-LICENSE.txt` 与 `.tmp/upstream-xiaobai-t9-README.md` 供核对），上游 Windows 目录与文件未改动。
- **`scheme/` 方案负载**：派生自上游 `output/data/` 的方案、词典、Lua 与配置，按上游 GPLv3 归属与义务提供；`xiaobai_simp.dict.yaml` 由上游发布安装包中的 `data/xiaobai.dict.yaml` 重建（仅改换行、`name` 与 `vocabulary` 字段，未臆造词条），`lua/t9_code_comment.lua` 为用户目录路径做 Linux 兼容修复，详见 [`docs/rime-audit.md`](docs/rime-audit.md) 与 [`scheme/README.md`](scheme/README.md)。
- **`linux/` 新代码**：各 `.cpp`/`.h`/`.sh`/CMake/打包脚本文件头均标注 `SPDX-License-Identifier: GPL-3.0-or-later`（与上游及 `scheme/` 的 GPLv3 兼容，根目录 `LICENSE` 为 GPLv3 全文）；`linux/scripts/t9-onboard` 为 Python 3 脚本（SPDX GPL-3.0-or-later），只调用系统 Onboard。选择依据、下载来源与校验值见 [`docs/licensing.md`](docs/licensing.md)。
- **随包的 Rime Lua 运行库**：`linux/vendor/rime-lua/` 随包分发面向 fcitx4 / librime 1.4.0 预构建的运行库与补丁（fcitx-rime 0.3.2 GPL-2.0-or-later、librime 1.4.0 与 librime-lua d284336 BSD-3-Clause、Lua 5.3.6 MIT），仅在运行期部署到当前用户 XDG 目录，源码获取方式与重建脚本见 [`linux/vendor/rime-lua/README.md`](linux/vendor/rime-lua/README.md)。Rime/Weasel、fcitx5/fcitx、onboard、OpenCC 及上游 Windows 安装包/二进制不包含在本仓库中；文档提到的其它第三方名称、包名与链接仅用于说明与系统依赖，权利归各自所有者。

## English Overview

This repository delivers **Xiaobai T9** for Linux: a Rime scheme payload (`scheme/`), a one-click installer (`t9-installer`), a control center (`t9-settings`, five pages plus an in-process tray), a soft-keyboard launcher (`t9-onboard`), the shared static library `libt9linux`, and Debian `/opt/apps` packaging. It reuses the system `fcitx5-rime`/`fcitx4-rime`, `librime`, `rime_deployer`, and `onboard` without replacing the system Rime engine; `linux/vendor/rime-lua/` ships a prebuilt fcitx4 Rime Lua runtime (fcitx-rime 0.3.2, librime 1.4.0 + librime-lua, Lua 5.3.6) that is deployed at runtime only into the user's `$XDG_CONFIG_HOME/fcitx/lib` (skipped on fcitx5). All writes go to the current user's XDG directories; `/usr/share/rime-data/default.yaml`, shared scheme data, and `/usr/share/onboard` are never modified; `t9-onboard` only reads the user background file. The current final Debian package version is **`0.1.0.0~alpha1-3`** (runtime/`version.h`/`--version` remain **`0.1.0.0~alpha1`** by design; packaging is frozen, no `.deb` was rebuilt in this round). On top of alpha1-3, this round completed the UOS control center audit fixes (F-C01..F-C15 / F-01..F-07, both trees in sync, see `docs/verification.md` §17): a cross-process/cross-thread deploy-and-reload mutex with fcitx4 stop→deploy→start ordering, no automatic rollback after commit, second-instance activation of the existing window, exact `StartupWMClass` matching, UI single-flight guards, and resolution of the light-theme readability issue F1. Both trees pass **28/28 CTest** (7220 checks on Deepin 25: C++ 6956 + wrapper 264; 7329 on the UOS 20 original machine 172.16.83.128: C++ 7065 + wrapper 264); the alpha1-3 `.deb` files are Deepin 25 12,167,928 bytes (SHA-256 `14dec235…b26f0`) and UOS 20 12,100,532 bytes (SHA-256 `f6e0c206…0daf`), see `docs/packaging.md` §5 and `docs/verification.md` §16. Earlier packages are history only.

- **Installer**: native DTK `DMainWindow` with the shared `window_chrome` title bar (title/icon/menu key; embed mode disabled only on DXCB or offscreen/minimal, see `docs/verification.md` §13.1) and a `DTabBar` with four tabs (environment check, install, uninstall/rollback, diagnostics log), `DListView`+`DStandardItem`+`DStyledItemDelegate` for diagnostics and transactions, `DTextEdit` log, `DFrame` option panel, `DDrawer` advanced options toggled by a `DCommandLinkButton` with six `DSwitchButton` controls, `DSuggestButton`/`DWarningButton`, default 940×760, scrollable install page, empty-state labels, no custom QSS, Chinese/English i18n and app icon. It performs atomic pre-commit file transactions (without automatic rollback after commit; on failure the saved files are kept and the UI distinguishes "saved but not effective" with a retry/manual-restart hint), explicit `schema_list` generation/merging into the user's `default.custom.yaml` (keeps available shared entries, user-available entries and comments/other patch keys, ensures `xiaobai_simp`, idempotent; falls back to the legacy `schema_list/+` append only when the shared `default.yaml` is unparseable; never touches `/usr/share/rime-data`), fcitx profile merge enabling `rime`, `rime_deployer --build`, live reload, Onboard layout installation and bundled Rime Lua runtime deployment; dependency suggestions are fcitx4-only on UOS 20 and `pkexec` runs only after explicit confirmation.
- **Control center**: native DTK `DMainWindow` (200 px native sidebar) with the shared `window_chrome` title bar (embed mode disabled only on DXCB or offscreen/minimal; plain `xcb` keeps embed mode to avoid a WM title bar on top), `DSwitchButton` toggles, `DStyledItemDelegate` lists, `DFrame`/`DPushButton`/`DCommandLinkButton`, no custom QSS. A second instance activates the existing window through `QLocalServer` + `fcntl` lock and exits 0 (`--screenshot`/tests excluded). Status page (environment, scheme and Onboard state; open installer, enable scheme, redeploy Rime, reload/start fcitx, start Onboard, switch to the `rime` IM, set the default Onboard layout, refresh); complete T9 settings (learning, phrase combination, spelling hints, completion, emoji, kaomoji, 19 fuzzy-Pinyin groups, 7-key delimiter/filter, arrow-key cursor/paging, extra-code, `menu/page_size` 1–9, `bmzs.txt` code display) with transactional apply/restore defaults and offline read-only mode; failed deploy/reload keeps saved files and reports "saved but not effective, retry or restart fcitx manually" instead of rolling back; skin page (4 built-in presets, `DStyledItemDelegate` theme list, apply/duplicate/delete/reset/edit, 10 color entries via `DLineEdit`+`DColorDialog`+reset with preedit highlight preview, eight image groups, offline preview, `.t9skin` import/export, external-change confirmation, `ReloadAddonConfig("classicui")`) plus the Onboard background (`$XDG_CONFIG_HOME/t9linux/onboard-background.png`, ≤2 MiB, ≤4096 px per side, regular files only, no symlink following); diagnostics (21 offline / 23 online read-only checks, `DStyledItemDelegate` level coloring, seven repair actions including “deploy Rime Lua runtime”, confirmation and result display); About page with short links (“project website”/“upstream repository”). `PageBusyGuard` serializes synchronous write actions without `processEvents(AllEvents)`. A SNI + DBusMenu tray runs in the same `t9-settings` process and offers open control center, show/hide/toggle Onboard, and quit, degrading silently without a session bus/Watcher/host. `--page status|t9|skin|diagnose|about` selects the screenshot page; `--offline` makes it read-only.
- **Desktop entries and soft keyboard**: three SVG icons and three `.desktop` entries (`cn.org.huansoft.xiaobai-t9-ime.{installer,settings,keyboard}`) are installed under `share/icons/hicolor/scalable/apps/` and `share/applications/`, with `StartupWMClass=t9-installer`/`t9-onboard`/`t9-settings` matching `app_identity.cpp` for exact dock/window matching. The `keyboard` entry launches the system Onboard user layout through the wrapper: `Exec=t9-onboard --layout xiaobai-t9 --size 380x413`. Before launching, the wrapper atomically deploys the bundled `xiaobai-t9.onboard`/`xiaobai-t9.svg` into the user's `$XDG_DATA_HOME/onboard/layouts/` (rejecting symlinks, user directory only, warning and falling back on missing resources or failure), locates the real system `onboard` (skipping itself), passes arguments through, draws the user background inside Onboard's keyboard area, and falls back to plain `onboard` on any anomaly. The layout is 380×413 with 32 keys, including the toolbar `settings`/`move`/`hide` buttons and a top candidate row `1`–`9` whose main-keyboard digit keysyms Rime `key_binder` uses to select candidates when a menu is open and to commit digits otherwise (on librime 1.4.0, `send_sequence` is unsupported; the installer adapts the user-directory schema template and the managed patch uses `{accept: N, send: N, when: always}` without an automatic Return, while librime >=1.5 keeps the upstream `send_sequence`).
- **Build**: C++17, CMake >= 3.16; `linux/scripts/build.sh` auto-detects the toolchain (Qt6/DTK6 preferred) and runs all 28 CTest cases. The same CMake/source tree builds with Qt5/DTK5; the final-byte build on Deepin 25 (Qt6/DTK6, Unix Makefiles, `TRANSLATIONS=ON`) passes **28/28 CTest cases** (7220 checks). UOS 20 original machine 172.16.83.128 (`.tmp/uos-v20` worktree; Qt 5.11.3, DTK 5.6.x, glibc 2.28, fcitx 4.2.9) builds cleanly with Qt5/DTK5 Ninja `TRANSLATIONS=ON` (127/127 targets) and passes **28/28 CTest cases** (7329 checks); its real-desktop verification confirms F-C08 contrast 5.57–19.77:1 (F1 resolved), F-C13 second-instance activation and exit 0, F-C14 exact `WM_CLASS`, and the real product chain on librime 1.4.0: installer-adapted user schema template and managed `xiaobai_simp.custom.yaml` both use 10 `send:N` bindings with 0 `send_sequence` and 0 invalid key binding. 1.25x scaling passed; dark theme was not verified (DTK 5.6.x reports LightType only) and 1.5x was not tested. See [`docs/verification.md`](docs/verification.md) §17 (historical alpha1-3/alpha1-2 campaigns in §3, §13, §15, §16).
- **Safety constraints**: the project does not intercept, listen to, rewrite, or synthesize system keyboard events; it uses no global keyboard hooks, `evdev`/`uinput`, `XRecord`/`XGrabKey`, `XTest`, `xdotool`/`ydotool`/`wtype`, `keyd`/`kanata`/`interception`, `udev hwdb`, `setxkbmap`/`xmodmap`, does not read `/dev/input`, does not auto-toggle `NumLock`/`CapsLock`, and never uses root/`pkexec` for key mapping. T9 mapping exists only in Rime `key_binder` (`KP_*` keysyms) and user-directory custom patches; the on-screen keyboard is only the Onboard user layout plus the `t9-onboard` launcher, started explicitly by the user; the in-process tray only calls Onboard's D-Bus `Show`/`Hide`/`ToggleVisible`. `pkexec` is only for explicitly confirmed official dependency installation. The bundled Rime Lua runtime and user layout are written only to user XDG directories.
- **Packaging**: the final Debian package `cn.org.huansoft.xiaobai-t9-ime` (`0.1.0.0~alpha1-3`) is staged under `/opt/apps/<appid>` with three desktop entries, three icons, `libt9linux.a`, headers, scheme/Onboard resources, the bundled fcitx4 Rime Lua runtime under `files/lib/t9linux/rime-lua/`, four `.qm` files, and `files/share` copies. `debian/links` exposes the three desktop entries under `/usr/share/applications/` and the three icons under `/usr/share/icons/hicolor/scalable/apps/` as six symlinks so the Deepin 25/UOS 20 launchers discover them; `debian/rules` excludes the bundled prebuilt runtime from shlibs and stripping via `override_dh_shlibdeps: dh_shlibdeps -Xlib/t9linux/rime-lua` and `override_dh_strip --no-automatic-dbgsym -Xlib/t9linux/rime-lua` (rules sha256 `e31999…c94661`, unchanged in alpha1-3). Final measured packages: Deepin 25 12,167,928 bytes (SHA-256 `14dec235…b26f0`, t4; Version/Architecture/6 symlinks/4 QM/3 binaries/Depends with no UOS-only leakage) and UOS 20 12,100,532 bytes (SHA-256 `f6e0c206…0daf`, t3; original machine build + 6/6 assertion verification); isolated `--version` probes (`0.1.0.0~alpha1`) were checked; no setuid and no replacement of the system Rime engine. Historical alpha1-2 packages (Deepin 25 12,161,568 bytes `f04aa556…9b5e4d`, UOS 20 12,100,996 bytes `53200a12…41b97`), alpha1-1 packages (Deepin 25 12,151,244 bytes `bfb238ba…b2e657`, UOS 20 12,086,728 bytes `4bec3dc6…d932375`), t11/t18 alpha2 packages (12,068,040 / 11,155,128 bytes) and the UOS t3 old-rules package (`t3-old-rules/`) are history only; `lintian` is not available locally and a real system install has not been exercised (see [`docs/packaging.md`](docs/packaging.md) §5).
- **Verification**: the final version in both trees remains the alpha1-3 metadata (`0.1.0.0~alpha1-3` package/changelog assertion; runtime assertion and `version.h` remain `0.1.0.0~alpha1` by design; the six `debian/links` symlinks retained). The final-byte builds on Deepin 25 and the UOS 20 original machine 172.16.83.128 both passed **28/28 CTest** cases (7220 and 7329 checks respectively). On UOS 20, `FcitxController::isRunning` treats `fcitx-remote` exit code 0 with stdout `0`/`1`/`2` as running (`0` = inactive/closed); only a non-zero exit code means not running, and exit 0 with empty/unknown output reports "cannot confirm". Real-machine verification confirmed the DDE-launched `/usr/bin/fcitx -d 2` + `/usr/bin/fcitx-remote` status 1/exit 0 and the ticket scenario `exit 0 + stdout=0` reproduced through a PATH-prepended fixture (real Rime config hashes unchanged). With `TRANSLATIONS=OFF` two pre-existing test failures remain (`tst_i18n.cpp:172`, `tst_install_tree.cpp:336-357`); final acceptance uses `TRANSLATIONS=ON` (28/28). Both real desktops show a single DTK title bar; screenshots were last regenerated on each real desktop (t7 Deepin 25, t3 UOS 20; hashes in `docs/verification.md` §3.5 and §13.3) and were not reshoot in alpha1-3 (UI structure unchanged). Translation sync: both trees' eight `.ts` files were updated via `t9-lupdate`/`t9-lrelease` with 0 unfinished / 0 obsolete / 0 empty entries. Known limits: on librime 1.4.0 digit keys no longer auto-append Return (degraded by design), the offscreen single-instance probe occasionally times out without an explicit session D-Bus address, real user `xiaobai_simp.userdb` may undergo LevelDB auto-recovery when SettingsService stops/starts fcitx4, and CLI/stderr diagnostics remain Chinese non-translated strings. See `docs/verification.md` §17.
- **Historical known issue F1 (resolved in this round by F-C08)**: under UOS 20 DTK5, `DPalette::TextLively` used to be near-white on light backgrounds, making the installer environment-check status column (“通过”) and conclusion line barely readable (`linux/installer/src/installer_window.cpp:128,859`; Deepin 25 was fine). All seven status-text occurrences in both trees were switched to `TextTitle`; UOS real-desktop contrast is now 5.57–19.77:1 (retest screenshot `f-c08-installer-page0.png`). The old UOS screenshot `installer-page0-check.png` (`725995071a8a…`) remains only as a historical baseline. See `.tmp/t17-verify-uos/report.md` §4 and `docs/verification.md` §13.3, §17.
- **Known limits**: live fcitx5 reload and desktop selection; live fcitx4 desktop input/switching; real Onboard popup rendering/click input/`gsettings` persistence (user layout loading and `move` drag were verified on the UOS 20 desktop); `t9-onboard` background rendering inside a live Onboard window; real skin-reload rendering; real desktop tray host; actual `pkexec` execution; `lintian` is missing (not run) and neither final alpha1-3 `.deb` has been installed/uninstalled on a real system; UOS dark theme (DTK 5.6.16 `themeType` is always LightType) and 1.5× scaling (1.25× passed); UOS 20 is accepted on the fcitx4 stack only (fcitx5 neither installed, tested, nor suggested). See [`docs/verification.md`](docs/verification.md) and [`docs/control-center.md`](docs/control-center.md).
- **Out of scope**: Weasel itself, `t9s2t` speech, `ceui` candidate UI, and the `t9skin` Weasel skin editor are not migrated (Linux manages fcitx5 classicui themes and the Onboard background instead). Prediction hints, preedit type, font size, and candidate direction have no Linux Rime target and are explained only, never written. Win+Space/global shortcuts, NumLock/CapsLock toggling, and synthetic key events are not implemented.
- **Licensing**: upstream Xiaobai T9 is GPLv3; the `scheme/` payload derives from upstream `output/data/` under GPLv3 terms; new `linux/` code and Debian packaging are GPL-3.0-or-later (`SPDX-License-Identifier: GPL-3.0-or-later`), with the full GPLv3 text in [`LICENSE`](LICENSE). `linux/vendor/rime-lua/` bundles the prebuilt fcitx4 Rime Lua runtime (fcitx-rime 0.3.2 GPL-2.0-or-later, librime 1.4.0 and librime-lua d284336 BSD-3-Clause, Lua 5.3.6 MIT) deployed only into the user XDG directory at runtime; build sources and script are in [`linux/vendor/rime-lua/README.md`](linux/vendor/rime-lua/README.md). The rationale, download source and checksums are in [`docs/licensing.md`](docs/licensing.md).
