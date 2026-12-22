# 集成验证报告（t8 集成、t16 最终集成复验、t17/t18 修复、UOS 20 最终同步复验与 alpha2 启动台入口修复：控制中心五页、皮肤、托盘、Onboard 包装器与打包）

本文记录小白 T9 Linux 在 t8 集成完成后的统一验证：控制中心状态 / T9 设置 / 皮肤 / 诊断与修复 / 关于五个页面、内置托盘、皮肤管理、软键盘背景与 `t9-onboard` 包装器、三入口资源与 Debian 打包在同一构建中的编译、26 项 CTest、9 张交付截图、文档与翻译一致性、安全合规静态扫描，以及 UOS 20（Qt 5.11.3 / DTK 5.6.16 / glibc 2.28 / fcitx4）在 `master-uos-v20` 工作树的最终同步复验（t9+t19，26/26、6506 checks，§7、§10.4）。t16 在 t8、t13、t14、t15 全部交付完成后，用干净构建目录（`.tmp/t16-build`）、重新打包的 `.deb`（`.tmp/t16-deb`）与重新生成的截图复验了同一套内容，结果与 t8 一致，并整理出 UOS 20 最终同步清单（§10.2）。t17 在 t16 基线上修复独立审查 F1（`settings_store.cpp` 的 26 字母映射），新增 78 项回归检查并重新通过全量 CTest（26/26、6335 checks，§10.3）；t18 修正 Debian/UOS 20 依赖备选并重建 `.deb`（11,156,252 字节，§5）；t19 将 t17/t18 修复合入 UOS 工作树，完成最终干净构建、CTest、翻译、真实只读 `--check` 与源码归档（§10.4）。后续用户验收反馈发现 alpha1 缺少系统 XDG 目录入口软链，导致 Deepin 25/UOS 20 启动台不显示三个 desktop 图标，alpha2 通过 `debian/links` 修复并重打双平台包（§11）。所有构建、测试、截图与临时文件只写入 `.tmp/`（UOS 临时目录在其用户工作目录）；未执行 `git commit`/`push`/`merge`，也未在真实系统执行安装/卸载。

## 1. 结论摘要

| 项目 | 结果 | 证据 |
| --- | --- | --- |
| 统一构建（`.tmp/t8-build`） | 配置、编译成功（Qt 6.8.0 / DTK 6.7.52 / fcitx5，`T9_BUILD_SETTINGS=ON`、`T9_BUILD_TESTS=ON`） | `.tmp/t8-build3.log` |
| 全量 CTest | **26/26 通过**，合计 **6257 checks**（C++ 25 项 6153 + Python 包装器 1 项 104）；并行 4.81 s、`-V` 逐项 12.56 s | §3.1；`.tmp/t8-ctest-final3.log`、`.tmp/t8-ctest-verbose.log` |
| t16 最终复验 | 干净构建 `.tmp/t16-build` 配置、编译成功；CTest **26/26**（6257 checks，12.51 s / `-V` 12.85 s）；重打包 `.deb` 11,155,600 B（sha256 `c03bc31d…bbe9ecb`）；9 张截图哈希与 `docs/images/` 一致；`.ts` 重新提取 0 新增、哈希未变 | §10；`.tmp/t16-*.log` |
| t17 F1 修复复验 | 干净构建 `.tmp/t17-build` 配置、编译成功；CTest **26/26**（**6335 checks**，13.49 s / `-V` 13.32 s）；`tst_settings_core` 196→274 checks（26 字母映射含 z→3、52 条 xform、写入无 NUL 且保留用户键） | §3.1、§10.3；`.tmp/t17-*.log` |
| 控制中心五页与 CLI 契约 | `--page status\|t9\|skin\|diagnose\|about` 均可用，未知页面退出码 2；`--screenshot` 隐式离线只读、输出 1000×780 PNG；`tst_control_center_e2e` 71 checks | §3.2、§3.5 |
| T9 完整设置页（t4） | 19 组模糊音、7 键分隔/筛选、方向键、多一码、emoji/颜文字、`page_size` 1–9 与 `bmzs.txt`；事务化应用/恢复默认、离线只读；`tst_t9_settings_page` 464 checks | §3.1 |
| 皮肤页（t10） | 预设/主题/8 组图片组、离线预览、`.t9skin` 导入导出、事务/回滚、`ReloadAddonConfig("classicui")`；`tst_skin_store` 1009 + `tst_skin_page` 501 checks | §3.1 |
| 内置托盘（t6） | 与 `t9-settings` 同进程的 SNI + DBusMenu，仅控制 Onboard 显隐/打开控制中心，无总线/无宿主静默降级；`tst_tray` 158 checks | §3.1 |
| 软键盘背景与包装器（t15） | 背景 PNG ≤2 MiB/≤4096 px/常规文件，原子替换到 `$XDG_CONFIG_HOME/t9linux/onboard-background.png`；`t9-onboard` 原样透传参数并在 Onboard 窗口内绘制，异常回退系统 `onboard`；`tst_onboard_background` 153 + `tst_onboard_wrapper` 104 checks | §3.1、§3.6 |
| 三入口与打包（t11/t12/t15；t16/t18 重打包） | 3 个 `.desktop` + 3 个 SVG；`/opt/apps/<appid>` 布局；最终 `.deb` 11,156,252 B、sha256 `60ab9c28…e963f38`、66 文件、26 目录、md5sums 68/68、6 份 desktop 经 desktop-file-validate 退出 0、dpkg-checkbuilddeps 退出 0（t16 为 11,155,600 B，t15 首建 11,155,172 B） | §3.7、§5、§10 |
| 翻译与文档 | 4 份 `.ts`：`t9-settings` 654 条 ×2、`t9-installer` 384 条 ×2，均 0 unfinished/0 obsolete；t16 `lupdate` 0 新增、哈希未变；文档无禁用旧称谓；9 张交付截图由 t8 生成并经 t16 复验哈希一致 | §3.3、§3.5 |
| 安全合规静态扫描 | `linux/`、`scheme/` 零命中；24 处命中行全部位于 `docs/`/`README.md` 的禁止性说明或上游行为描述，无实现/配置/脚本命中 | §3.4 |
| t18 F3 依赖修复复验 | `debian/control` 的 `Recommends` 9 项备选与 `tst_package_layout` 151 checks；主树 `.tmp/t18-deb` 重建 `.deb` 11,156,252 B（sha256 `60ab9c28…e963f38`）、`md5sums` 68/68、6 份 desktop 退 0、`dpkg-checkbuilddeps` 退 0 | §5、`docs/packaging.md` |
| UOS 20 最终同步复验（t9+t19，已完成） | `.tmp/uos-v20`（`master-uos-v20`，未提交）保留主树 t8/t13/t14/t15 新功能并合入 UOS/fcitx4 适配及 t17/t18 修复；UOS 20 干净构建 119/119 步、CTest **26/26（6506 checks）**（`tst_settings_core` 326、`tst_package_layout` 151、`tst_install_tree` 16/16 场景、控制中心 8 项、`tst_onboard_layout` 1107、包装器 104）；真实只读 `--check` 选中 fcitx4、`selectionValid=true`、缺失仅 `librime-data-stroke`；未构建 `.deb`、未执行真实安装/卸载；最终归档 `t9-uos-final-20261223-0015.tar.gz` | §7、§10.4 |
| alpha2 启动台入口修复（验收反馈后） | 主树与 UOS 工作树均升级 `0.1.0.0~alpha2-1`，新增 `debian/links` 6 条 `/usr/share` 软链；主树 CTest 26/26、6342 checks，UOS CTest 26/26、6513 checks；Deepin `.deb` 11,155,128 B（sha256 `356a33a7…83fadeb`）、UOS `.deb` 11,096,756 B（sha256 `a4a79bfb…8c3f`），各已复制到对应机器 Desktop；解包核验 `md5sums`、6 条软链、6 份 desktop、无 setuid 通过；真实 `dpkg -i` 与启动台显示未实机验收 | §11；`.tmp/acceptance/alpha2-verify-*.log` |

## 2. 环境与构建配置

- 运行环境（chroot 内 `/run/host/rootfs`）：Deepin 25，内核 `6.18.63-amd64-desktop-rolling` x86_64，Qt 6.8.0、DTK 6.7.52、glibc 2.38、fcitx5 / fcitx5-rime、librime 1.17.0、Onboard 1.4.1。
- 工具链包装器 `.tmp/toolchain/bin/`：`t9-run`/`t9-sh`（`unshare -rm` + `chroot`，仓库绑定挂载到 `/mnt`，固定 `HOME=/mnt/.tmp/home`、`XDG_*` 位于 `.tmp/home`、`TMPDIR=/mnt/.tmp/tmp`、`T9_SYSROOT=/`、默认 `QT_QPA_PLATFORM=offscreen`）、`t9-cmake`、`t9-ctest`、`t9-lupdate`、`t9-lrelease`。截图与测试需要独立 XDG 时在 `t9-run` 内以 `env` 显式覆盖；所有写入仍位于 `.tmp/`。
- 构建配置与命令：

```bash
.tmp/toolchain/bin/t9-cmake -S linux -B .tmp/t8-build \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DT9_BUILD_SETTINGS=ON -DT9_BUILD_TESTS=ON \
  -DT9_LRELEASE_EXECUTABLE=/usr/lib/qt6/bin/lrelease \
  -DT9_LUPDATE_EXECUTABLE=/usr/lib/qt6/bin/lupdate
.tmp/toolchain/bin/t9-cmake --build .tmp/t8-build -j"$(nproc)"
.tmp/toolchain/bin/t9-run setpriv --bounding-set=-dac_override \
  ctest --test-dir /mnt/.tmp/t8-build --output-on-failure
```

t16 最终复验使用全新的干净构建目录 `.tmp/t16-build`（配置日志 `.tmp/t16-configure.log`、编译日志 `.tmp/t16-build.log`），其余参数相同：

```bash
.tmp/toolchain/bin/t9-cmake -S linux -B .tmp/t16-build \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DT9_BUILD_SETTINGS=ON -DT9_BUILD_TESTS=ON \
  -DT9_LRELEASE_EXECUTABLE=/usr/lib/qt6/bin/lrelease \
  -DT9_LUPDATE_EXECUTABLE=/usr/lib/qt6/bin/lupdate
.tmp/toolchain/bin/t9-cmake --build .tmp/t16-build -j"$(nproc)"
.tmp/toolchain/bin/t9-run setpriv --bounding-set=-dac_override \
  ctest --test-dir /mnt/.tmp/t16-build --output-on-failure
```

干净构建只有 2 条既有告警（`linux/tests/tst_transaction.cpp:192`、`:200` 的 `hex escape sequence out of range`），与本轮改动无关。

- 测试执行说明：chroot 内进程为 uid 0，`tst_installer_core.cpp:426-427` 的只读目录权限断言会被 root 绕过，直接以 root 运行时该测试 2/302 失败（与 t15 记录一致）；以 `setpriv --bounding-set=-dac_override` 去除 DAC 覆盖后 26/26 通过。该处理仅影响测试运行方式，不改变产品逻辑。`tst_onboard_wrapper` 是 Python 脚本测试（由 `find_program(python3)` 注册，`PYTHONDONTWRITEBYTECODE=1`、`TIMEOUT 180`），其余为 C++ 测试；界面测试在 CTest 中设置 `QT_QPA_PLATFORM=offscreen` 与 `T9_TEST_TMP`。

## 3. 构建、测试与文档一致性

### 3.1 全量 CTest（26/26；6257 → 6335 → UOS 6506 checks）

`setpriv` 运行 `.tmp/t8-ctest-final3.log`：26/26 通过、4.81 s；`ctest -V` 运行 `.tmp/t8-ctest-verbose.log`：26/26 通过、12.56 s，逐项检查数由输出 `PASS <name> (<n> checks)` 与 Python `tst_onboard_wrapper: 104 checks, 0 failures` 汇总（C++ 25 项合计 6153，总计 6257）。

t16 在干净构建上复跑：`.tmp/t16-ctest.log` 26/26 通过、12.51 s；`.tmp/t16-ctest-verbose.log` 26/26 通过、12.85 s；逐项输出 `PASS <name> (<n> checks)` 与 `tst_onboard_wrapper: 104 checks`，各测试检查数与此前一致，合计仍为 6257。

t17 在全新构建目录 `.tmp/t17-build` 配置、编译后复跑：`.tmp/t17-ctest.log` 26/26 通过、13.49 s；`.tmp/t17-ctest-verbose.log` 26/26 通过、13.32 s；逐项输出 `PASS <name> (<n> checks)` 与 `tst_onboard_wrapper: 104 checks`，`tst_settings_core` 由 196 增至 274 checks（+78），其余 25 项不变，C++ 25 项合计 6231、总计 6335。下表为 t17 后的当前计数（`tst_settings_core` 一行在 t8/t16 日志中为 196）。

t19 将 t17/t18 修复同步到 UOS 20 工作树后在 `~/t9-uos/build-final` 复跑：CTest 26/26、**6506 checks**（C++ 25 项 6402 + `tst_onboard_wrapper` 104），逐项日志 `.tmp/uos-transfer/ctest-final-verbose.log`；`tst_settings_core` 326（保留 UOS 2 个专用测试块并合入 t17 的 78 项回归）、`tst_package_layout` 151、`tst_install_tree` 16/16 场景。UOS 逐项计数与主树的平台差异（`tst_environment` 109、`tst_dependency_installer` 63、`tst_installer_core` 379、`tst_installer_offscreen` 91、`tst_settings_core` 326）以 §10.4 日志为准；下表保持主树 t17 基线，不混入 UOS 计数。

| 分组 | 测试 | checks | 覆盖摘要 |
| --- | --- | ---: | --- |
| 核心库 | `tst_xdg_paths` | 61 | XDG/HOME 回退、`XDG_*` 覆盖、fcitx4/fcitx5 用户目录解析与非法路径拒绝 |
| 核心库 | `tst_executables_process` | 87 | 可执行文件定位、进程启动/环境/输出/退出码 |
| 核心库 | `tst_fcitx_profile` | 112 | fcitx profile 解析、合并、保留未知段与键 |
| 核心库 | `tst_rime_patch` | 118 | `default.custom.yaml` 合并、保留用户键/注释、模板跳过 |
| 核心库 | `tst_transaction` | 166 | 事务清单、备份、原子写入、失败回滚与恢复 |
| 核心库 | `tst_environment` | 93 | 系统、Qt/DTK、fcitx、librime、Onboard、Rime 资源探测 |
| 核心库 | `tst_fcitx_controller` | 140 | fcitx5 运行判定、重载、输入法切换、空段过滤；fcitx4 命令构造 |
| 核心库 | `tst_onboard_adapter` | 80 | Onboard 发现、布局安装/移除、启动命令与 `t9-onboard` 包装器优先选择 |
| 核心库 | `tst_onboard_layout` | 1107 | `xiaobai-t9.onboard` 与 SVG 31 键结构、候选行、几何一致性（§3.6） |
| 核心库 | `tst_rime_deployer` | 117 | `rime_deployer` 命令构造、执行、超时与失败 |
| 核心库 | `tst_dependency_installer` | 44 | 缺失包建议、包名校验、`pkexec` 命令构造与回退 |
| 核心库 | `tst_install_service` | 240 | 隔离 XDG 安装/卸载事务、方案复制、profile 合并、部署/重载、失败回滚 |
| 核心库 | `tst_i18n` | 105 | 语言标签优先级、翻译目录与 `T9_SYSROOT`、zh_CN/en_US `.qm` 加载、应用身份与三入口名称 |
| 资源/打包 | `tst_package_layout` | 151 | `debian/` 元数据、`/opt/apps` 布局、3 桌面入口/3 图标、绝对 Exec、`files/share` 副本、幂等与非法输入 |
| 包装器 | `tst_onboard_wrapper` | 104 | `t9-onboard` 路径解析、PNG 校验、背景加载、系统 `onboard` 定位、绘制辅助、补丁安装与回退 e2e |
| 控制中心 | `tst_settings_core` | 274 | 设置读取/异常值提示/校验/合并写入、T9 受管键往返、诊断、Onboard 与输入法命令构造、离线/无框架；t17 增加 26 字母映射（含 z→3）、52/54 条 xform、写入无 NUL 且保留用户键的回归 |
| 控制中心 | `tst_settings_ui` | 471 | DTK 外壳与五页、导航与按钮状态、点击路径、写保护、`T9CheckBox`、托盘降级、截图、源码约束 |
| 控制中心 | `tst_t9_settings_page` | 464 | 控件↔设置双向映射、19 组模糊音、`page_size` 边界、分隔符/方向/多一码、事务应用/恢复默认、离线与失败展示 |
| 控制中心 | `tst_skin_store` | 1009 | classicui 键级补丁、预设/发现/应用/副本/删除/重置/保存编辑、事务回滚、外部变更、`.t9skin` 导入导出、重载状态 |
| 控制中心 | `tst_skin_page` | 501 | 皮肤页离线浏览/内存预览、图片组三态与自定义 PNG、按钮与二次确认、导入导出拒绝、背景状态/原子替换/清除 |
| 控制中心 | `tst_onboard_background` | 153 | 背景路径解析、PNG 校验、符号链接/超限/目录拒绝、原子替换失败保留旧文件、权限 0600/0700、缩略图 |
| 控制中心 | `tst_tray` | 158 | SNI/DBusMenu 对象与属性、菜单布局/事件、Onboard 显示/隐藏/切换、Watcher/Host 迁移、无总线降级、`stop()` 注销 |
| 控制中心 | `tst_control_center_e2e` | 71 | 真实 `t9-settings` 进程：五页 `--page`/未知页退出 2、`--screenshot` 1000×780 互异、离线不写 XDG、zh/en 帮助与渲染、夹具回放（§3.2） |
| 安装器 | `tst_installer_core` | 302 | 安装器选项/check JSON/事务安装、卸载、回滚、依赖与失败路径 |
| 安装器 | `tst_installer_offscreen` | 84 | 离屏启动安装器窗口，校验页签切换、阻塞状态、诊断文本与“自检通过” |
| 安装器 | `tst_install_tree` | 123 | 统一构建 `cmake --install` 前缀：3 个程序、方案 22 文件、Onboard 2 文件、4 个 `.qm`、3 图标/3 桌面入口、前缀内 `--check` 与 `--screenshot` |

### 3.2 控制中心行为契约与页面

- 页面注册：`linux/settings/src/main.cpp` 在 `SettingsWindow` 中依次注册 `status`（状态概览）、`t9`（T9 设置）、`skin`（皮肤）、`diagnose`（诊断与修复）、`about`（关于）；`--page` 取值 `status|t9|skin|diagnose|about`，未知页面输出 `Unknown page: <name> (choices: status, t9, skin, diagnose, about)` 并以退出码 2 结束、不渲染窗口；`--lang auto|zh_CN|en_US` 与 `--offline`、`--screenshot <路径>` 由命令行解析。旧 `pages.{h,cpp}` 已删除，主窗口与测试均不再引用（`tst_settings_ui` 断言 `pages.h` 不存在）。
- `tst_control_center_e2e`（71 checks，真实进程）：在 `T9_TEST_TMP` 下的隔离 XDG 与 `offscreen` 平台运行构建出的 `t9-settings`，回放可提交夹具 `linux/settings/tests/fixtures/control-center-xdg/`（合成的 fcitx5 `profile`、`classicui.conf`、Rime `default.custom.yaml`/`xiaobai_simp.schema.yaml`、Onboard `xiaobai-t9.onboard` 与 `sysroot/etc/os-release`）。覆盖：帮助文本页面清单、`--page` 五页均可截图且五份 PNG 摘要互不相同、默认页面可截图、未知页面退出码 2、非法截图路径报错、离线截图前后隔离 XDG 无新增/变更文件且不执行外部命令、`zh_CN`/`en_US` 下帮助/错误/界面渲染随翻译目录切换（构建启用翻译时）、夹具内容按只读方式重放。
- 设置页与皮肤页的控件/状态契约由 `tst_t9_settings_page`、`tst_skin_page` 在离屏 GUI 下逐项验证（见 §3.1 表）；托盘的 SNI/DBusMenu 协议另在 t5 的私有 `dbus-daemon` 夹具中完成 104 项联调（脚本为一次性验证，未入库；入库测试为 `tst_tray` 158 checks）。
- 关于页展示范围（状态概览、T9 设置、皮肤、诊断修复、关于、内置托盘；部署安装器；不迁移 Weasel 本体/`t9s2t`/`ceui`/`t9skin`；用户 XDG 约束）与应用标识 `cn.org.huansoft.xiaobai-t9-ime`，截图见 §3.5。

### 3.3 国际化与文档一致性

- `.ts` 源位于 `linux/translations/`：`t9-settings_{zh_CN,en_US}.ts` 各 654 条、`t9-installer_{zh_CN,en_US}.ts` 各 384 条；`type="unfinished"`/`"obsolete"`/`"vanished"` 均为 0。`lupdate`/`lrelease` 经 `t9-update-translations` 目标与 `.tmp/toolchain/bin/t9-{lupdate,lrelease}` 执行；`lrelease` 产出 4 个 `.qm`，运行时不搜索 cwd/源码树，仅 `$T9_I18N_DIR` 或 `<appDir>/../share/t9linux/i18n`。界面文本全部经 `tr()`/UTF-8；`tst_i18n` 105 checks 覆盖语言选择与加载。t8 新增的皮肤页、背景区、托盘与关于页文案已补齐 zh_CN/en_US（`.tmp/t8-i18n/` 记录提取/回填脚本与 JSON，各语言空翻译 0）。
- t16 复验：在 `.tmp/t16-build` 上执行 `cmake --build .tmp/t16-build --target t9-update-translations`（日志 `.tmp/t16-lupdate.log`），4 份 `.ts` 的 source text 均为已有条目（settings 654、installer 384，0 new）；执行前后 SHA-256 一致（`.tmp/t16-ts-before.sha`），XML 解析仍为 0 unfinished/obsolete/vanished/空翻译。皮肤页背景区新增的中英文文案（含“此设置与 fcitx5 皮肤互不影响”“重启 Onboard 后生效”）在两种语言中均已翻译。
- 文档同步范围：`README.md`（中文正文与 English Overview 同步：五页、托盘、皮肤、`t9-onboard`、三入口、26 项测试与截图；t16 复验记录）；`docs/control-center.md`（重写为五页 + 托盘 + 皮肤 + 背景 + E2E 测试清单）；`docs/core-library.md`（模块、构建/安装规则、测试表与已验证/未验证清单）；`docs/installer.md`（截图与 t8 验证记录、`文件数: 21` 口径）；`docs/tool-mapping.md`（`t9-onboard`、布局尺寸与 `themes` 映射段落）；`docs/packaging.md`（t15/t16 打包记录与最终 `.deb`）；`docs/verification.md`（本文 §1–§9 与 §10）。仅保留与实现一致的说明，未新增流水账。
- 表述清理：`README.md`、`docs/` 对被禁用的旧项目称谓（含带括号写法）0 命中；仅 `tst_settings_ui.cpp` 保留 4 处否定性断言，校验界面不含该词。
- 测试与文档中涉及的关键数字统一口径：主树 CTest 26 项 / 6335 checks（t8/t16 记录为 6257；t17 新增 78 项回归）；UOS 20 t19 最终 26 项 / 6506 checks（t9 收尾 6428；t17 回归 +78）；安装器方案 `manifest.json` 22 条目、可安装负载 21 个、界面“文件数: 21”；隔离安装事务 25 个路径；交付截图 9 张（安装器 4 + 控制中心 5）。
- t17/t18/t19 文档同步：`README.md`、`docs/tool-mapping.md`、`docs/core-library.md` 与本文同步更新 F1/F3 修复、回归计数与分支基线说明（主工作树 `wip/t9-linux-polish-20261222-1717` 为 t16 基线并含 t17/t18 修复；UOS 20 最终同步与复验记录写在 `master-uos-v20` 工作树 `.tmp/uos-v20` 的 `docs/verification.md`，t19 同步更新该工作树 README、verification、tool-mapping、core-library、packaging 并将 F2 证据链回传本文件 §10.4；主树 `.ts` 仍为 654/384 条，UOS 工作树 installer 399 条 ×2、settings 666 条 ×2，均 0 unfinished/obsolete/空翻译）。

### 3.4 安全合规静态扫描

- 扫描命令（`linux/`、`scheme/`、`docs/`、`README.md`，排除 `build*`）：模式 `evdev|uinput|/dev/input|XRecord|XGrabKey|XTest|xdotool|ydotool|wtype|keyd|kanata|interception|hwdb|setxkbmap|xmodmap|libinput|WH_KEYBOARD_LL|WH_MOUSE_LL|键盘钩子|按键注入|按键合成|模拟输入`。结果：**24 处命中行全部位于 `docs/` 与 `README.md`**（按匹配行计：tool-mapping 11、README 5、verification 2、core-library 2、rime-audit/installer/control-center/skin-audit 各 1），均为“不拦截/不监听/不合成”的约束说明、上游 Windows 行为审计或“不迁移”说明；**`linux/` 与 `scheme/` 零命中**。
- 仓库脚本仅 3 个：`linux/scripts/build.sh`（构建）、`linux/scripts/stage-apps-layout.sh`（打包目录布局/Exec 改写/校验）、`linux/scripts/t9-onboard`（软键盘启动器）；测试脚本 `linux/tests/tst_onboard_wrapper.py` 只写 `T9_TEST_TMP`。`t9-onboard` 仅定位并 `exec` 系统 `onboard`，在用户要求背景时通过 Onboard 自身窗口模块绘制背景并原样透传参数，不读取 `/dev/input`、不挂钩、不注入/合成按键；无背景时等价于系统 `onboard`。没有任何全局键盘钩子、事件拦截/重写/合成、NumLock/CapsLock 切换、系统键盘布局改写或 `pkexec` 按键映射代码。
- `strace` 未用于追踪真实系统调用；静态扫描覆盖实现、配置、脚本与夹具。构建产物/包内无 setuid/setgid（`dpkg -c` 核对，见 §5），无 `/usr/share/rime-data`、`/etc`、`/usr/lib/debug` 写入。
- 宿主只读不变量：`/run/host/rootfs/usr/share/rime-data/default.yaml` 在 t8 期间的 SHA-256 为 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`，与 t14/t16/t18 记录一致，未修改。t8 的写入仅发生在仓库 `.tmp/` 内（构建 `.tmp/t8-build`、测试 `T9_TEST_TMP`、截图夹具 `.tmp/t8-{doc,shots3}`、翻译 `.tmp/t8-i18n`）。

### 3.5 GUI 截图与夹具

交付截图位于 `docs/images/`（9 张），2026-12-22 由 t8 在隔离 XDG + `offscreen` 下重新生成，并逐张以图像读取目检（**代理目检，非人工验收**）：

| 截图 | 尺寸 / 字节 / sha256 前 12 位 | 内容 |
| --- | --- | --- |
| `installer-page0-check.png` | 940×760 / 182719 / `e29b86c78db7` | 环境检查页：17 项（通过 12、提醒 1、阻塞 0、信息 4）、结论行与建议，fcitx5、方案源文件目录与 `文件数: 21`、Onboard 布局与已提交事务提示 |
| `installer-page1-options.png` | 940×760 / 70137 / `3cf3bc19af61` | 安装页：将执行摘要（启用 `xiaobai_simp`、配置 fcitx5 profile、部署、重载、安装 Onboard T9 布局）、路径、`高级选项` 折叠区与按钮 |
| `installer-page2-rollback.png` | 940×760 / 48496 / `bd60cb0b871b` | 卸载与回滚页：已提交事务 `20261222-143930-13abb883`、时间、文件数 25 与恢复说明 |
| `installer-page3-diagnostics.png` | 940×760 / 211756 / `575330dd30ac` | 诊断日志页：完整检查清单（含“方案源文件…`文件数: 21`”）、事务提示、复制/打开控制中心按钮 |
| `settings-status.png` | 1000×780 / 90767 / `c603dff0e141` | 状态概览：系统/Qt/DTK、fcitx5、Rime 用户目录、lib rime/Lua、Onboard 与 T9 布局已安装、方案已启用；离线提示与禁用按钮 |
| `settings-t9.png` | 1000×780 / 123667 / `8d1d39a70001` | T9 设置：输入与候选（学习、组合、编码提示、超四字联想、9 个/页、数字编码提示）、表情与联想；`已开启/已关闭` 状态标识与蓝底白勾/空心框；所需方案文件缺失提示 |
| `settings-skin.png` | 1000×780 / 95839 / `d5bae280038e` | 皮肤页：当前 fcitx5 classicui 绑定、4 个内置预设 + 系统只读 `deepin-dark`、深浅色配对、操作按钮与 8 组图片组起始行；离线提示 |
| `settings-diagnose.png` | 1000×780 / 72383 / `d68579574dd0` | 诊断与修复（离线 21 项）：错误 1、警告 1、提示 3、正常 16；列表与详情面板（分组/级别/标题/详情/可用修复），离线禁用修复按钮 |
| `settings-about.png` | 1000×780 / 92308 / `2a2fe3565fcf` | 关于：控制中心范围（五页 + 内置托盘）、部署安装器、不迁移项、安全约束、许可证/链接与用户数据路径 |

完整 sha256：

```text
e29b86c78db711c147d2dfdab12e3902d4838392609f275efe765627330800b3  docs/images/installer-page0-check.png
3cf3bc19af61e4f267fbef9db0e48913f8eed661eab9ad4bd7d262b9b9983e5f  docs/images/installer-page1-options.png
bd60cb0b871bc84dc42cf29be83402857e1156e81085fa2529737857b013d271  docs/images/installer-page2-rollback.png
575330dd30acac9cf46ada360c4112402a7074b4dda039ff48fcde6cae43ab5c  docs/images/installer-page3-diagnostics.png
2a2fe3565fcfcda0cb49aad5ac9f03ad5e42b92009b34fed2c1fb0e0f0f61920  docs/images/settings-about.png
d68579574dd043d13a548442994f9d67a56485d4801e99a866e1d3f9c7728a64  docs/images/settings-diagnose.png
d5bae280038ec1f9cfa9df6a15e1978ff11fa81521da5ae30b66646227a1e178  docs/images/settings-skin.png
c603dff0e1411ebdfba01ed41206f73c6c310d89dd5495fffeecdf296fd5e358  docs/images/settings-status.png
8d1d39a70001dc9520dc2965d19110ccb05c86346714d677cadc2c68ca2b1aff  docs/images/settings-t9.png
```

- 控制中心夹具 `.tmp/t8-shots3/`：隔离 XDG 中预置 fcitx5 `profile`（默认 `pinyin` 组含 rime）、`classicui.conf`（`Theme=deepin-light`、`DarkTheme=deepin-dark`、`UseDarkTheme=True`）、`xiaobai_simp.custom.yaml`、`data/onboard/layouts/xiaobai-t9.onboard` 与 SVG；`t9-settings --screenshot <png> --page <page> --lang zh_CN` 生成 5 张 1000×780 截图（在 `t9-run` 内以 `env` 覆盖隔离 `HOME`/`XDG_*` 后执行；见 §2 的包装器说明）。截图只读回放夹具，不写真实 XDG。
- 安装器夹具 `.tmp/t8-doc/`：隔离 HOME/XDG + 假 `fcitx5`/`fcitx5-remote`/`rime_deployer`/`onboard`/`gsettings`/`pkexec`/`apt-get` + `T9_SYSROOT=/run/host/rootfs`；先在该夹具执行 `t9-installer --install --yes`（生成事务 `20261222-143930-13abb883`，`entries` 25 项），再用 `--scheme-dir scheme --resources-dir linux/resources/onboard --page 0..3 --screenshot` 生成 4 张 940×760 截图。`scheme/` 清单 22 条目（含 `default.custom.yaml` 模板），实际安装负载 21 个 + 合并 `default.custom.yaml` + fcitx5 `profile` + 2 个 Onboard 布局 = 25 个路径；诊断页“方案源文件…`文件数: 21`”。
- 截图信息以程序逻辑与夹具为准；离线模式下“输入法运行状态/Onboard 运行状态”显示“未探测（离线模式）”，不代表真实运行状态。

### 3.6 Onboard T9 布局结构测试与隔离加载（t5 初建；t13 增补顶部候选行）

- t13 变更：Onboard 布局与 SVG 在工具栏下新增第 1 行 9 个候选键（`key-cand-1`–`key-cand-9`，主键盘数字 keysym `0x31`–`0x39`，标签 `1`–`9`，`group="t9-candidate"`），面板由 380×360 调整为 380×413，原四行 T9 键整体下移 53px；`.onboard` 键数由 22 增至 31（29 个输入/功能键 + `settings`/`hide`）。Rime `key_binder` 在 `has_menu` 时把普通数字 `1`–`9` 映射为 `KP_1`–`KP_9` 选择候选，无候选时按 `send_sequence "{n}{Return}"` 提交数字；原九宫格 `KP_*` 键不变。SVG 候选行几何：`y=49`、`h=48`、`w=36`、间距 `5`、`x=8..372`；原键行 `y=102/179/256/333`（高 72）。
- 结构测试 `tst_onboard_layout`（1107 checks，PASS；t13 在 `.tmp/t13-build` 构建并复测，t8 全量复测不变）：解析 `linux/resources/onboard/xiaobai-t9.onboard` 与 `xiaobai-t9.svg`，核对 XML 可解析、31 个键与 SVG 几何一一对应且不越界/不重叠、键 id 集合与文件顺序（`settings`/`hide`、`key-cand-1..9`、原 20 个 T9 键）、数字顺序 `7 8 9 / 4 5 6 / 1 2 3`、`0` 横跨三列、左列标点顺序 `， 。 ？ ！`、方向键十字布局、`settings`/`hide` 复用 `key_defs.xml` 模板且不带 `char`/`keysym`/`label` 属性、候选项 `group=t9-candidate`/keysym `0x31`–`0x39`/标签 `1`–`9`/tooltip 含“候选”，并断言候选行位于工具栏下、所有原 T9 键行之上。
- 隔离 XDG 加载（Onboard 自身 `LayoutLoaderSVG`，t13 复测）：`.tmp/t13-isolated/verify_loader.py` 在隔离 HOME/`XDG_*` 下以只读 `INSTALL_DIR=/usr/share/onboard`（chroot 宿主 rootfs）加载用户目录布局，输出 `.tmp/t13-isolated/loader.log`：`Onboard-Loader: OK (xiaobai-t9, 31 keys, 31 SVG geometries matched)`；候选行 9 个 `rect` 的 `x=8,49,90,131,172,213,254,295,336`、`y=49`、`w=36`、`h=48`，原键最小 `y=102`。加载只读系统资源，未创建窗口、未触碰宿主配置。
- 边界：未在真实 X11/Wayland 会话渲染 Onboard 弹窗、未人工点击验证按钮与输入效果；真实桌面验收待用户进行（§8）。`t9-onboard` 背景绘制在 Onboard 窗口内进行，真实 Onboard 版本兼容性未实机验收（§7、§8）。

### 3.7 安装器离屏自检与安装树

- `tst_installer_offscreen`（84 checks）：离屏启动安装器窗口，校验窗口可见/尺寸、初始页签、诊断项与阻塞状态一致性、框架选择、四页签切换与越界拒绝，末尾输出“自检通过”。
- `tst_install_tree`（123 checks）：对统一构建 `cmake --install --prefix <隔离前缀>` 校验 `bin/t9-{installer,settings,onboard}`、`share/t9linux/scheme/`（22 个文件：`manifest.json`、`README.md`、`default.custom.yaml` 模板与 21 个可安装负载）、`share/t9linux/onboard/{xiaobai-t9.onboard,xiaobai-t9.svg}`、`share/t9linux/i18n/` 4 个 `.qm`、`share/icons/hicolor/scalable/apps/` 3 个 SVG 与 `share/applications/` 3 个 `.desktop`（含 `Exec`/`Icon`/`X-Deepin-AppID`、`Name[zh_CN]`/`Name[en_US]` 断言；`keyboard` 的 `Exec=t9-onboard --layout xiaobai-t9 --size 380x413`）；随后在源码树外运行安装后的 `t9-installer --check --json`（`ready=true`、`scheme.fileCount=21`、`framework.selected=fcitx5`、资源目录指向前缀）与 `t9-settings --screenshot`。所有写入在 `T9_TEST_TMP`/临时前缀。
- `tst_package_layout`（151 checks）：核对 `debian/` 元数据；在临时前缀模拟 `/opt/apps/<appid>/files` 运行 `linux/scripts/stage-apps-layout.sh`，验证 `entries/applications` 3 个入口绝对 Exec（`/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/t9-{installer,settings}` 与 `t9-onboard --layout xiaobai-t9 --size 380x413`）、`files/share` 副本保持相对 Exec、3 个 SVG/图标名匹配、`files/bin` 三程序存在且可执行、重复执行幂等、缺包装器或 Exec 偏离时失败且不创建 `entries/`。

## 4. 隔离端到端验证（t14/t16/t18 历史记录）

t14/t16/t18 的原始临时目录（`.tmp/repair-e2e`、`.tmp/repair2-*`、`.tmp/t18-*` 等）已清理，以下为历史记录摘要；t8 未重跑真实 `rime_deployer` 的完整安装/卸载链路，当前方案的隔离安装夹具见 §3.5。

- **t14 安装与探针**（`.tmp/repair-e2e`，当时方案 19 个负载）：`--install --yes --json` 退出码 0，事务 `20261221-143122-f35fb00e`，`deployed=true`、`rolledBack=false`、`reloaded=false`（验证时 fcitx5 未运行），`writtenPaths` 23 项（19 个方案负载 + 2 个 Onboard 布局 + 合并后的 `default.custom.yaml` + fcitx5 `profile`）；真实 `rime_deployer --build` 成功，临时 `rime_probe` 在 Rime 进程内调用 `process_key` 传入 X11 keysym `KP_6`/`KP_4`（不经过操作系统输入栈、不注入系统按键）得到 `preedit=[64] cursor=2` 与 7 个候选（你/呢/日/米/兒/迷/擬），验证了方案安装、custom patch 启用、真实部署与 Rime 九宫格处理链路。
- **t14 卸载与恢复**：`--uninstall --yes --transaction … --json` 退出码 0，`restoredPaths` 23 项、`redeployed=true`、`reloaded=false`；用户原有 `default.custom.yaml` 与 `profile` 逐字节恢复，方案与 Onboard 布局移除，`--check --json` 回到方案未启用、无事务；保留的 Rime 运行期产物（`build/`、`*.userdb/`、`user.yaml`）符合设计。
- **t14 失败回滚**：预置无效 `schema_list` 使真实部署器失败，`--install --yes --json` 退出码 1，`ok=false`、`deployed=false`、`rolledBack=true`、`writtenPaths=[]`；用户配置 SHA-256 与回滚前一致，方案/Onboard 文件不存在，事务目录留作审计。
- **t16 无会话总线/无 fcitx5 路径**：`env -u DBUS_SESSION_BUS_ADDRESS` 等隔离下 `--check` 与 `--install` 均不误报 fcitx 运行中，`reloaded=false`；`writtenPaths` 23 项（当时方案 19 个负载）与合并结果一致。
- **t18 独立复审**：给出 `verdict=pass`，在 `.tmp/t18-run` 重跑无总线安装/探针/卸载，在 `.tmp/t18-rollback` 验证失败回滚；宿主 6 路径快照不变，8 张截图哈希未变。
- **与当前树的差异**：当前 `scheme/manifest.json` 为 22 条目、可安装负载 21 个（新增 `xiaobai_kaomoji` 相关负载与 `dicts/ywz.dict.yaml` 等），隔离安装事务因此为 25 个路径；t8 只在 `.tmp/t8-doc` 用假 `rime_deployer` 验证安装事务与截图，未重跑真实部署器完整 E2E。

## 5. 安装树与打包（Debian / `/opt/apps`）

- 最终 `.deb` 由 t18 在 t17 修复与 F3 依赖备选修正后重建（`.tmp/t18-deb/`，`dpkg-buildpackage -b -us -uc` 退出 0）：`cn.org.huansoft.xiaobai-t9-ime_0.1.0-1_amd64.deb`，11,156,252 字节，SHA-256 `60ab9c286e04373aeecb917f534fecc9dd0dea1382d0dca8d829d144be963f38`；`dpkg-deb -f` 的 `Recommends` 正确输出备选字段，`md5sums` 68/68 通过，6 份 desktop 经 `desktop-file-validate` 均退出 0（installer/settings 仅有多主分类提示，keyboard 无提示），`dpkg-checkbuilddeps` 在 chroot 内退出 0（详见 `docs/packaging.md`）。上一版 `.deb` 由 t16 在全部集成（t8 + t13/t14/t15）完成后的快照 `.tmp/t16-deb/` 重建（`dpkg-buildpackage` 退出 0，日志 `.tmp/t16-deb-build.log`）：11,155,600 字节，`Installed-Size: 35134` KB，SHA-256 `c03bc31de49a38516f0cd62af1e471b8b1613cccf28784e60481031f3bbe9ecb`；应用根 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/` 含 66 个文件、26 个目录（`entries/applications` 3 个 `.desktop`、`entries/icons/hicolor/scalable/apps` 3 个 SVG、`files/share/applications` 3 个、`files/share/icons` 3 个、`files/bin/{t9-installer,t9-onboard,t9-settings}` 0755、`files/lib/libt9linux.a` 与 CMake 包配置、`files/include/t9linux/` 16 个头文件、方案 24 个文件（`manifest.json` + `README.md` + 22 个清单文件）、Onboard 2 个文件、i18n 4 个 `.qm`）；包外仅 `/usr/share/doc/<appid>/{changelog.Debian.gz,copyright}`；`md5sums` 68/68 通过；无 setuid/setgid、无 `/usr/share/rime-data`、`/etc`、`/usr/lib/debug` 或 `t9-keyboard`。与 t15 首建（11,155,172 字节，SHA-256 `e3183059…3d2fe5`）相比，差异仅为 `files/bin/t9-settings` 与其两份 `t9-settings_*.qm`（t8 后续关于页与翻译回填后的最终产物），其余文件哈希一致。
- 三个桌面入口的 `entries/applications` 绝对 `Exec` 为 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/t9-installer`、`…/t9-settings`、`…/t9-onboard --layout xiaobai-t9 --size 380x413`；`files/share/applications` 副本保持相对 `Exec`（`t9-installer`/`t9-settings`/`t9-onboard --layout xiaobai-t9 --size 380x413`）；`Icon` 与 `X-Deepin-AppID` 对齐；`desktop-file-validate` 对 entries 与 files/share 共 6 份 desktop 均退出 0（installer/settings 仅有 `Settings;Utility;` 多主分类提示，keyboard 无提示）；`entries/icons` 与 `files/share/icons` 共 6 个 SVG 及源码 3 个 SVG 均通过 XML 解析；解包目录中 `t9-installer --version` / `t9-settings --version`（offscreen）正常，`t9-onboard` 在隔离 XDG、PATH 前置假 `onboard` 时输出 `FAKE-ONBOARD --layout xiaobai-t9 --size 380x413` 并退出 0（原样透传，无背景回退路径）。
- 打包脚本 `linux/scripts/stage-apps-layout.sh` 先校验后写入：要求 `files/bin` 三个程序存在且可执行，接受 CMake 相对 Exec 或已改写绝对 Exec（幂等），`files/share` 保持相对，缺失或偏离时失败且不创建 `entries/`。
- 历史记录：t6 首个 `.deb` 10,840,100 字节（sha256 `320c2d81…ca0c00`，63 文件，2 桌面入口/2 图标）；t12 增补 keyboard 第三入口后的 `.deb` 10,838,712 字节（`Installed-Size` 34038 KB，67 md5sums，3 入口/3 图标）；t15 增补 `t9-onboard` 包装器后的当前 `.deb` 见上。完整打包说明与逐项校验见 [`docs/packaging.md`](packaging.md)。
- 限制：本机无 `lintian`（未做 lintian 检查）；`.deb` 未在真实系统安装/卸载（仅解包核验与隔离目录运行 `--version`/`--help`/离屏启动）；UOS 20 上未生成 `.deb`（§7）。

## 6. 宿主不变性与只读边界

- t8 期间共享 `default.yaml` 只读复核：`/run/host/rootfs/usr/share/rime-data/default.yaml` 的 SHA-256 为 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`，与 t14/t16/t18 一致；未修改共享 Rime/Onboard 数据。
- 构建、测试、截图与翻译回填的全部写入都位于仓库 `.tmp/`（`.tmp/t8-build`、`.tmp/t8-doc`、`.tmp/t8-shots3`、`.tmp/t8-i18n` 等）或 `T9_TEST_TMP`；Chroot 包装器将仓库绑定到 `/mnt`，`HOME`/`XDG_*`/`TMPDIR` 全部指向 `.tmp/`，`T9_SYSROOT` 只读映射宿主 rootfs。
- 真实用户目录与宿主 `/usr/share` 未被本次验证写入；`.deb` 构建在 `.tmp/t15-deb/`、`.tmp/t16-deb/` 内完成；t16 的干净构建、测试、翻译提取、截图复验与打包全部写入 `.tmp/t16-*`。未执行 `pkexec`/`--install-deps`，未切换 NumLock/CapsLock，未启动真实 Onboard/输入法守护进程（截图与测试为 offscreen 与夹具进程）。t16 再次复核 `/run/host/rootfs/usr/share/rime-data/default.yaml` SHA-256 仍为 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`。
- t14/t18 的 6 路径宿主快照（含用户真实 XDG 与 `/run/host/rootfs/usr/share/{rime-data,onboard}`）在历史记录中安装前后排序 diff 为空；t8 未重复该快照，只读复核了 `default.yaml` 哈希与仓库状态。

## 7. UOS 20 最终同步复验（t9+t19，已完成）

UOS 20（`uos@172.16.83.128`，`ID=uos`、`VERSION_ID=20`、`VERSION_CODENAME=eagle`，GCC 8.3.0、glibc 2.28、Qt 5.11.3、DTK 5.6.16，fcitx4 栈：fcitx 4.2.9 + fcitx-rime 0.3.2、librime 1.4.0、librime-data 0.38、libopencc2-data 1.0.5、policykit-1、onboard 1.4.1.23-1，`librime-data-stroke` 有候选未安装，仓库无 fcitx5-rime、librime-plugin-lua/octagram、rime-prelude/rime-essay）的最终同步与复验已在独立工作树 `.tmp/uos-v20`（分支 `master-uos-v20`，HEAD `116efc5`，未提交）完成；主树 `wip` 工作树仅更新本文件，未改动代码/测试/翻译/资源。详细记录见该工作树 `docs/verification.md` §7、§10.2–§10.3 与本文 §10.4。

- **同步范围与保留功能**：t9 将 t16 主树工作树的 t8/t13/t14/t15 新功能同步到 UOS 工作树 `.tmp/uos-v20`（不恢复旧 `pages.{h,cpp}`）并逐文件移植 UOS/fcitx4 适配，保留五页控制中心、`SkinPage`/`SkinStore`、`TrayIcon`、`OnboardBackground`、`t9-onboard` 包装器、三桌面入口/图标、31 键/380×413 Onboard 布局与安装规则；t19 再合入 t17 F1（`settings_store.cpp` 26 字母映射 + 78 项回归并入 UOS `tst_settings_core`，保留 UOS 专用测试块）与 t18 F3（`debian/control` 9 项 `Recommends` 备选 + `tst_package_layout` 151 checks）。UOS 与 fcitx4 适配包括：Qt 5.11/Threads/lrelease 兼容、fcitx4 查询不传 `-n`、UOS 缺失包映射限定为 fcitx4 栈真实包名（fcitx、fcitx-rime、librime-data、librime-data-stroke、libopencc2-data、policykit-1）、`librime-plugin-lua` 缺失作为手动安装阻塞提示（不提供虚构包名），并清理旧“未验证/仅代码级”文案。当前工作树相对主树工作区共 45 个文件差异（35 个代码/翻译/构建与新增测试 + 10 个文档，详见 §10.4）。
- **UOS 最终构建与测试**：在 `~/t9-uos/src-final` / `~/t9-uos/build-final` 以 `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS=ON` 配置/编译（119/119 步；日志 `.tmp/uos-transfer/configure-final.log`、`build-final.log`）；CTest **26/26、6506 checks**（C++ 25 项 6402 + `tst_onboard_wrapper` 104；逐项日志 `.tmp/uos-transfer/ctest-final-verbose.log`），`tst_install_tree` 16/16 场景、控制中心 8 项、`tst_settings_core` 326、`tst_package_layout` 151、`tst_onboard_layout` 1107 全部通过；UOS 上 `python3-gi` 与 Onboard 模块可用，包装器 104 checks（含回退夹具）通过。
- **运行期修复与根因**：`settings_store.cpp` 的 `kMapping` 已在 UOS 工作树为 26 字符（t17 补 `static_assert` 与回归），此前“UOS Qt5 将不完整 UTF-8 解码写入 NUL”的描述已更正为 t17 的根因（原 25 字符映射使 `'z'` 取到结尾 NUL，主树 Deepin 25/Qt 6.8.0 同样复现）；fcitx4 运行状态与当前输入法查询不使用 `-n`/D-Bus，UOS 安装器与诊断仅提示 fcitx4 栈缺失项。
- **真实只读 `--check`**：隔离 HOME/XDG、保留 DBUS，退出 0；`active/selected=fcitx4`、`requested=auto`、`selectionValid=true`、`missingPackages=[librime-data-stroke]`、`ready=false`；诊断计数 blocking 1 / warning 4 / pass 8 / info 4；fcitx4 当前输入法按设计跳过且未调用 `-n`；rime-lua 为手动安装阻塞项，输出无 fcitx5-rime / librime-plugin-lua 引导；JSON `.tmp/uos-transfer/realcheck-final.json`、日志 `.tmp/uos-transfer/realcheck-final.log`。`--help` 中英文与 UOS 最终翻译经 `tst_i18n`（105 checks）验证。
- **翻译**：UOS 最终 `lupdate`/`lrelease` 0 新增，4 份 `.ts` 为 installer 399 条 ×2、settings 666 条 ×2，0 unfinished/obsolete/空翻译；`tst_i18n` 105 checks 通过；哈希与主树 `.ts`（654/384 条）分别记录在 §10.4 与工作树文档。
- **最终归档与旧归档**：最终源码归档 `.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz`（排除 `.git`/`.tmp`/`.agent-teams`）及文件级清单 `.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz.files.sha256`，逐文件与 `.tmp/uos-v20` 一致；旧 `.tmp/uos-transfer/t9-uos-final.tar.gz`（sha256 `079fff38…b30ce9dae`，2026-12-22 23:17，与最终工作树存在 19 个文件中间态差异）已改名为 `t9-uos-intermediate-20261222-2317.superseded.tar.gz`，并写入 `t9-uos-intermediate-20261222-2317.SUPERSEDED.md`。最终归档大小/哈希见 §10.4 与 `.sha256` 文件。
- **边界**：UOS 上未构建 `.deb`、未执行真实安装/卸载；未修改共享 `/usr/share/rime-data` 等文件；未拦截/监听/合成键盘事件；真实 fcitx4 桌面输入/切换、真实 Onboard/托盘/皮肤渲染与 `gsettings` 持久化未实机验收；`master-uos-v20` 与 `wip` 均保持开放，未执行 `git commit`/`push`/`merge`。

## 8. 未验证项与限制

- **真实桌面交互**：fcitx5 运行中的 `fcitx5-remote -r` 重载、桌面输入框选词、`fcitx5-remote -s rime` 切换与状态判定仅经单元测试/隔离假命令覆盖，未在运行中的真实 fcitx5 桌面实测；安装/卸载在验证时按设计跳过重载（`reloaded=false`）。
- **Onboard 与软键盘**：真实 X11/Wayland 会话中的 Onboard 弹窗渲染、按键点击、`gsettings` 默认布局持久化未实机验收（隔离 XDG 下 `gsettings set` 退出 0，但随后读取未观察到持久化）；`t9-onboard` 背景绘制依赖系统 Onboard 的 Python 模块（`OnboardGtk`/`LayoutView`）与 `python3-gi`、`gdk-pixbuf`、`cairo`，真实 Onboard 版本兼容性与视觉效果未实机验收；依赖缺失时向 stderr 警告并回退系统 `onboard`。`t9-onboard` 只是软键盘启动器，不是常驻第三程序。
- **皮肤**：真实 fcitx5 `ReloadAddonConfig("classicui")` 重载生效与主题在真实桌面的渲染未实机验收；离线预览为内存近似绘制；fcitx4 下皮肤写入禁用（Onboard 背景不受影响）；不提供 Weasel `weasel.yaml` 键名、自绘候选窗、候选网格/动画、托盘位图自定义。
- **托盘**：SNI/DBusMenu 已在私有 `dbus-daemon` 夹具与 `tst_tray` 中验证；真实桌面托盘宿主（StatusNotifierHost/Watcher）的接管、图标显示与点击交互未实机验收；无宿主/无总线静默降级。
- **安装器/打包**：未在真实系统安装/卸载 `.deb`；本机无 `lintian`；`--install-deps`/`pkexec` 未执行，仅命令构造与单元测试覆盖；真实系统 `gsettings`/Onboard 默认布局持久化未验证；`tst_installer_core` 的 root 权限断言需非 DAC 覆盖运行（`setpriv`），直接以 chroot uid 0 运行会失败 2/302（环境限制）。
- **历史 E2E 与当前方案**：真实 `rime_deployer` 完整安装/卸载/失败回滚/无总线 E2E 来自 t14/t16/t18（当时 19 个方案负载、23 路径），当前 21 个负载/25 路径未重跑真实部署器 E2E；`scheme/` 的已知编码告警（`Encode failure × 11 条`，如 `3D龙` 等词条）未逐条审计，未修改上游数据。
- **工具链**：主树 Deepin 25（Qt 6.8.0/DTK 6.7.52/glibc 2.38）全量构建验证（t8 集成构建、t16 干净重建复验、t17 修复后 `.tmp/t17-build` 与 t18 重打包）；UOS 20（Qt 5.11.3/DTK 5.6.16/glibc 2.28/fcitx4）已完成最终同步复验（`~/t9-uos/build-final`，26/26、6506 checks，§7、§10.4）；主树与 UOS 计数分别来自 `.tmp/t8-ctest-verbose.log`、`.tmp/t16-ctest-verbose.log`、`.tmp/t17-ctest-verbose.log`、`.tmp/uos-transfer/ctest-final-verbose.log`。
- **测试稳定性**：`tst_onboard_wrapper` 曾在 t8 并行全量运行中出现 1 次偶发失败（重跑与后续全量均通过），根因未复现；不影响功能结论，但真实 CI 建议保留重跑或串行执行该测试。
- **截图与渲染**：截图来自 `offscreen` 平台与隔离夹具，不等同于真实 X11/Wayland 合成器下的缩放、字体与交互；为代理目检，非人工验收。
- **未执行 git 操作**：本次集成全部改动仍在工作树中（分支 `wip/t9-linux-polish-20261222-1717`），未 commit/push/merge；t17/t18 修复仅在工作树中；t19 仅更新本文件并完成 UOS 工作树 `.tmp/uos-v20`（分支 `master-uos-v20`）的最终同步、复验与归档（§10.4）；t16、t17、t18、t19 均未执行 git 写操作，`wip` 与 `master-uos-v20` 均保持开放。

## 9. 证据文件

- 构建：`.tmp/t8-build/`（CMakeCache：`T9_BUILD_SETTINGS=ON`、`T9_BUILD_TESTS=ON`、Qt 6.8.0、lrelease/lupdate 路径），构建日志 `.tmp/t8-build2.log`（t15 包更新后全量增量）、`.tmp/t8-build3.log`（about/翻译更新后）；t16 干净构建 `.tmp/t16-build/`、`.tmp/t16-configure.log`、`.tmp/t16-build.log`。
- 测试：`.tmp/t8-ctest-final3.log`（26/26、4.81 s）、`.tmp/t8-ctest-verbose.log`（逐项 checks、12.56 s）；t16 复验 `.tmp/t16-ctest.log`（26/26、12.51 s）、`.tmp/t16-ctest-verbose.log`（26/26、12.85 s）；CTest 工作目录 `.tmp/t8-build/Testing/Temporary/`、`.tmp/t16-build/Testing/Temporary/`。
- t17 修复：`.tmp/t17-build/`、`.tmp/t17-configure.log`、`.tmp/t17-build.log`（仅 2 条既有 `tst_transaction` 告警）、`.tmp/t17-ctest.log`（26/26、13.49 s）、`.tmp/t17-ctest-verbose.log`（26/26、6335 checks、13.32 s；`tst_settings_core` 274 checks）。
- 翻译：`linux/translations/*.ts`（654/384 条、0 unfinished/obsolete）、`.tmp/t8-i18n/`（提取/回填脚本与各语言 JSON、旧 `.ts` 备份）、`.tmp/t16-lupdate.log` 与 `.tmp/t16-ts-before.sha`（t16 重新提取 0 新增、哈希未变）；t15 的 UOS 快照 `.tmp/uos-transfer/main-settings-ts-updated/`。
- 截图：`docs/images/` 9 张（§3.5 表）；生成夹具 `.tmp/t8-shots3/`（控制中心）与 `.tmp/t8-doc/`（安装器，含 `run.sh`、`out/`、`state/t9linux/transactions/20261222-143930-13abb883/`）；t16 复验输出 `.tmp/t16-shots/`（9 张 PNG，与 `docs/images/` 哈希一致）。
- 打包：t18 最终 `.tmp/t18-deb/cn.org.huansoft.xiaobai-t9-ime_0.1.0-1_amd64.deb`（11,156,252 字节，sha256 见 §5；`dpkg-deb -f`、解包与 `desktop-file-validate` 见 `docs/packaging.md`）；t16 上一版 `.tmp/t16-deb/cn.org.huansoft.xiaobai-t9-ime_0.1.0-1_amd64.deb`（11,155,600 字节，sha256 见 §5）、`.tmp/t16-deb-build.log`、`.tmp/t16-deb/{extract,control}/`；t15 首建 `.tmp/t15-deb/cn.org.huansoft.xiaobai-t9-ime_0.1.0-1_amd64.deb`（11,155,172 字节）、`.tmp/t15-deb-build.log`、`.tmp/t15-build/`；`.tmp/t8-debcheck/`（t8 解包复核）。历史 t6/t12 `.deb` 在 `.tmp/t6-deb-final2/`、`.tmp/t12-deb/`。
- Onboard 布局：`linux/resources/onboard/xiaobai-t9.{onboard,svg}`；结构测试 `.tmp/t8-build`（`tst_onboard_layout` 1107 checks），t13 隔离加载 `.tmp/t13-isolated/{verify_loader.py,loader.log}`；包装器/背景测试见 `.tmp/t8-build/test-tmp/` 下 `T9_TEST_TMP`。
- 历史 E2E：t14/t16/t18 原始日志目录已清理，记录保留于本文 §4 与旧版本说明；当前隔离安装夹具 `.tmp/t8-doc/`。
- UOS：`.tmp/uos-transfer/{t9-uos-final-20261223-0015.tar.gz,t9-uos-final-20261223-0015.tar.gz.sha256,t9-uos-final-20261223-0015.tar.gz.files.sha256,configure-final.log,build-final.log,ctest-final-verbose.log,lupdate-final.log,realcheck-final.json,realcheck-final.log,ts-final-before.sha,ts-final-after.sha,t9-main-sync-guide.md}`、旧归档 `t9-uos-intermediate-20261222-2317.superseded.tar.gz` 与 `t9-uos-intermediate-20261222-2317.SUPERSEDED.md`、`.tmp/uos-v20-notes.md`、`.tmp/uos-v20/`（工作树，不提交）；远端 `~/t9-uos/src-final`、`~/t9-uos/build-final`。
- 宿主只读复核：`/run/host/rootfs/usr/share/rime-data/default.yaml` SHA-256 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`。

## 10. t16 最终集成复验与 UOS 20 最终同步记录

### 10.1 复验范围与结果

t16 在 t8、t13、t14、t15 全部交付完成后（工作树未提交）进行最终集成复验，全部临时文件位于 `.tmp/t16-*`：

| 项目 | 命令 / 方法 | 结果 | 证据 |
| --- | --- | --- | --- |
| 干净构建 | `.tmp/toolchain/bin/t9-cmake -S linux -B .tmp/t16-build`（参数同 §2）后 `--build .tmp/t16-build -j"$(nproc)"` | 配置、编译退出 0；仅 2 条既有 `tst_transaction` 告警 | `.tmp/t16-configure.log`、`.tmp/t16-build.log` |
| 全量测试 | `.tmp/toolchain/bin/t9-run setpriv --bounding-set=-dac_override ctest --test-dir /mnt/.tmp/t16-build --output-on-failure`（另跑 `-V`） | **26/26 通过，6257 checks**；12.51 s / `-V` 12.85 s；逐项检查数与 §3.1 表一致 | `.tmp/t16-ctest.log`、`.tmp/t16-ctest-verbose.log` |
| 翻译同步 | `cmake --build .tmp/t16-build --target t9-update-translations` | 4 份 `.ts` 0 新增；settings 654、installer 384，0 unfinished/obsolete/vanished/空翻译；执行前后 SHA-256 一致 | `.tmp/t16-lupdate.log`、`.tmp/t16-ts-before.sha` |
| 截图复验 | 以 `.tmp/t16-build` 的 `t9-settings` 与 `t9-installer` 重跑 `.tmp/t8-shots3` / `.tmp/t8-doc` 夹具 | 9 张 PNG SHA-256 与 `docs/images/` 完全一致，无需替换 | `.tmp/t16-shots/` |
| 重新打包 | `.tmp/t16-deb/src` 快照（排除 `.tmp`/`.git`/`.agent-teams`）内 `IMMUTABLE_DISABLE_REMOUNT=true dpkg-buildpackage -b -us -uc` | 退出 0；`.deb` 11,155,600 字节，SHA-256 `c03bc31de49a38516f0cd62af1e471b8b1613cccf28784e60481031f3bbe9ecb`；解包核验见 §5 | `.tmp/t16-deb-build.log`、`.tmp/t16-deb/` |
| 桌面入口校验 | chroot 内 `desktop-file-validate` 校验 entries 与 files/share 共 6 份 desktop；3 个 SVG 经 XML 解析 | 6 份均退出 0（installer/settings 仅 `Settings;Utility;` 提示）；SVG 均通过 | `.tmp/t16-deb/extract/` |
| 解包运行冒烟 | 解包目录运行 `t9-installer --version`、`t9-settings --version`（offscreen）；PATH 前置假 `onboard` 运行 `t9-onboard --layout xiaobai-t9 --size 380x413` | 版本输出正常；包装器输出 `FAKE-ONBOARD --layout xiaobai-t9 --size 380x413` 并退出 0（参数原样透传、无背景回退路径） | `.tmp/t16-deb/extract/` |
| 集成一致性审阅 | 核对启动路径、背景路径/校验/提示、尺寸与翻译 | 桌面入口、控制中心 `SettingsService::startOnboard`、托盘 `TrayIcon::startOnboard` 均经 `OnboardAdapter` 启动 `t9-onboard`（无包装器回退系统 `onboard`），尺寸 `380x413`；皮肤页背景区仅经 `OnboardBackground` 读写 `$XDG_CONFIG_HOME/t9linux/onboard-background.png`，与 fcitx5 皮肤操作互不触发，成功提示包含“重启 Onboard 后生效”；包装器只读取该用户路径并定位系统 `onboard`；源码/脚本/资源/测试无 `380x360` 残留 | 本文 §3、§5 |
| 宿主不变量 | 只读复核共享 `default.yaml` 与工作树 | SHA-256 仍为 `dd55653a…a45382`；无宿主系统目录写入；`git` 无写操作 | §6、§9 |

- t16 只修改文档 `docs/verification.md`、`docs/packaging.md`、`README.md`；未修改源码、资源、翻译或测试（t8 集成的代码/资源/翻译/测试均已在工作树中），未提交任何构建或打包中间产物。

### 10.2 UOS 20 最终同步清单（t16 准备的历史计划；实际执行见 §10.4）

以下清单是 t16 时为 t19 准备的**历史同步计划**（当时设想将 25 个 UOS 工作树改动逐文件移植回主树）；t19 实际未向主树移植这些改动，主树在 t19 仅更新本文件；实际执行范围是：将 t17 F1 与 t18 F3 同步到 `.tmp/uos-v20`（`master-uos-v20` 工作树），在 UOS 上复验并生成最终归档，结果见 §10.4 与 §7。历史清单保留如下，仅作对照（历史计划，实际执行见 §10.4）：

1. **分支与基线（历史计划，实际执行见 §10.4）**：从当前 `wip/t9-linux-polish-20261222-1717` 工作树创建 `master-uos-v20`（保持 `wip` 与 `master-uos-v20` 开放，不删除、不关闭）；以 `.tmp/uos-transfer/t9-main-sync-guide.md` 为准，将 `.tmp/uos-v20` 的 25 个已跟踪文件改动逐文件移植到主树，不整体覆盖主树文件。**t19 实际未执行该移植**：主树仅更新本文件，未移植 UOS 25 项、未改其他文件；实际执行范围见 §10.4。
2. **必移植的 UOS/fcitx4 适配**：`linux/CMakeLists.txt`、`linux/cmake/t9linuxConfig.cmake.in`、`linux/scripts/build.sh` 的 Qt 5.11/Threads/lrelease 兼容；`environment`、`dependency_installer`、`fcitx_controller`、`profile_merge`（或当前树对应文件）优先并仅使用 fcitx4，UOS 缺失包映射限定为 fcitx4 栈（fcitx、fcitx-rime、librime-data、librime-data-stroke、libopencc2-data、policykit-1），fcitx4 查询不传 `-n`；安装器（`installer_core`、`installer_options`、`installer_window`）与控制中心诊断的 fcitx4 文案与行为；对应测试（`tst_environment`、`tst_dependency_installer`、`tst_installer_core`、`tst_installer_offscreen`、`tests/test_support.cpp` 等）。
3. **保留主树新功能（不得回退）**：`SettingsWindow` 原生外壳与 `main.cpp` 页面注册（status/t9/skin/diagnose/about）、`T9SettingsPage`、`SkinPage`/`SkinStore`、`TrayIcon`、`OnboardBackground`、`t9-onboard` 包装器与三桌面入口/图标、`xiaobai-t9` 31 键/380x413 布局（t13）、Onboard 背景区（t14）、`OnboardAdapter` 包装器优先启动与 `stage-apps-layout.sh` 三入口/CMake 安装规则（t15）。旧 `pages.{h,cpp}` 已删除，UOS 侧旧 `tst_settings_core` 断言按主树新契约调整，不恢复旧页。
4. **翻译合并**：以主树 4 份 `.ts` 为基（`t9-settings` 654 条 ×2、`t9-installer` 384 条 ×2，0 unfinished），合入 UOS 新增条目（t9 工作树的 installer 399 条与 settings 664 条快照 `.tmp/uos-transfer/main-settings-ts-updated/`），在 UOS 上重新执行 `lupdate`/`lrelease`，确保中英均 0 unfinished/obsolete/空翻译后再运行 `tst_i18n`。
5. **UOS 20 复验**（`T9_QT_MAJOR=5`、`T9_DTK_MAJOR=5`、`T9_BUILD_SETTINGS=ON`、`lrelease`/`lupdate` 指向 `/usr/lib/qt5/bin/*`）：全量配置与构建；全量 CTest（应覆盖主树 26 项，含 `tst_install_tree`、控制中心 8 项、`tst_onboard_wrapper`、`tst_onboard_layout` 1107、`tst_skin_*`、`tst_package_layout`；`t9-onboard` 的背景路径依赖 `python3-gi` 与 Onboard 模块，缺失时记录回退测试结果）；真实只读 `--check` 复核 `active/selected=fcitx4`、`selectionValid=true`、缺失仅 `librime-data-stroke`；t13 候选行/尺寸、t14 背景、t15 包装器/三入口、t8 控制中心在 UOS 隔离/离屏下复验；UOS 不构建 `.deb`、不执行真实安装/卸载。
6. **约束**：只写当前用户 XDG 与用户 Rime 目录；不修改 `/usr/share/rime-data`、`/usr/share/onboard` 等共享文件；不拦截、监听或合成键盘事件；UOS 远端临时文件放其工作目录，主树临时文件只放 `.tmp/`；未获用户验收前不执行 `git commit`/`push`/`merge`。
7. **遗留项（历史计划；其中 UOS 工作树最终同步与复验已在 t19 完成，见 §10.4，不再列为遗留）**：真实桌面交互（fcitx5 重载/选词、Onboard 窗口背景渲染与 `gsettings` 持久化、真实 SNI 托盘宿主、皮肤重载渲染）、真实系统 `.deb` 安装与 `lintian`、真实 `rime_deployer` 完整 E2E（当前 21 负载/25 路径未重跑），以及 UOS 上 `librime-plugin-lua` 缺失时的 Blocking 提示（手动安装，不提供虚构包名）。

### 10.3 t17 修复记录（F1：T9 设置 algebra 的 26 字母映射）

t10 独立审查发现 `linux/settings/src/settings_store.cpp` 的 `kMapping` 只有 25 个字符（`"8889994445556661111222333"`），而 `digitForLetter()` 以 `letter - 'a'` 为下标取映射，`'z'` 取到字符串结尾 NUL，导致 `algebraLines()` 生成 `xform/^z/<NUL>/` 与 `xform/z/<NUL>/` 并写入用户 `xiaobai_simp.custom.yaml`。t17 在主树 `wip/t9-linux-polish-20261222-1717`（未提交）修复：

- **修复**：`kMapping` 改为 26 字符 `"88899944455566611112223333"`（p,q,r,s→1、t,u,v→2、w,x,y,z→3，`'z'`→`'3'`），并加 `static_assert(sizeof(kMapping) - 1 == 26)` 防止再次漏字符。
- **回归测试**：`linux/settings/tests/tst_settings_core.cpp` 新增 78 项检查（196→274）：26 字母逐项覆盖两条 xform（含 `xform/^z/3/`、`xform/z/3/`）、默认 52 条与 Filter 54 条 xform、全部规则无 NUL；`save` 后 `xiaobai_simp.custom.yaml` 含 52 条 xform、无 NUL/U+FFFD，保留用户注释与 `custom_phrase/dict_file` 等其他键；重新 `load()` 无警告且设置等于默认。
- **验证**：全新构建目录 `.tmp/t17-build`（配置 `.tmp/t17-configure.log`、编译 `.tmp/t17-build.log`，仅 2 条既有 `tst_transaction` 告警）；`tst_settings_core` PASS 274 checks；全量 CTest 26/26、6335 checks（`.tmp/t17-ctest.log` 13.49 s、`.tmp/t17-ctest-verbose.log` 13.32 s；C++ 25 项 6231 + `tst_onboard_wrapper` 104）。未改变 `.ts`（无新增界面文案），未改动 UOS 工作树，未执行 git 写操作。
- **根因更正**：该缺陷与 UOS、Qt5 或 UTF-8 解码无关——主树 Deepin 25（Qt 6.8.0）同样复现，任何平台都会因下标越界取到 NUL。UOS 工作树此前文档中“UOS Qt5 将不完整 UTF-8 解码写入 NUL”的成因描述是错误的，t19 同步时按本节更正。
- **分支基线**：主工作树 `wip/t9-linux-polish-20261222-1717` 是 t16 集成基线并含 t17 修复（t18 打包依赖备选修正见 `debian/control` 与 `docs/packaging.md`）；UOS 20 最终同步与复验记录写在 `master-uos-v20` 工作树（`.tmp/uos-v20`）的 `docs/verification.md`（由 t19 执行并回传主树），两处计数以各自构建日志为准。

### 10.4 t19 终验记录（F2：UOS 20 最终同步、构建、CTest、翻译与归档）

t19 在 `.tmp/uos-v20`（分支 `master-uos-v20`，HEAD `116efc5`，未提交）完成 F2；主树工作树仅修改本文件，未改代码/测试/翻译/资源，也未移植 t9 的 25 个 UOS 工作树改动（§10.2 为 t16 准备的历史计划）。最终工作树相对主树工作区差异为 45 个文件（35 个代码/翻译/构建与新增测试 + 10 个文档）。

- **最终同步**：在 t9 集成的 `master-uos-v20` 工作树上合入 t17 F1 与 t18 F3（`settings_store.cpp` 26 字符映射 + `static_assert`、`tst_settings_core` t17 78 项回归并保留 UOS 2 个专用测试块、`debian/control` 9 项 Recommends 备选、`tst_package_layout` 151 checks），并同步 UOS 相关文档；未恢复旧 `pages.{h,cpp}`，未改动 t8/t13/t14/t15 新功能。UOS 工作树最终 C++ 计数：`tst_environment` 109、`tst_dependency_installer` 63、`tst_installer_core` 379、`tst_installer_offscreen` 91、`tst_install_tree` 123、`tst_settings_core` 326、`tst_package_layout` 151、`tst_i18n` 105。
- **最终构建**：`.tmp/uos-v20` 快照传至远端 `~/t9-uos/src-final`，在全新 `~/t9-uos/build-final` 以 `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS=ON T9_BUILD_TESTS=ON` 配置/构建（lrelease/lupdate 指向 `/usr/lib/qt5/bin/*`）；配置退出 0、构建 **119/119 步退出 0**，仅 2 条既有 `tst_transaction.cpp` 编译告警；本地日志 `.tmp/uos-transfer/configure-final.log`、`build-final.log`。
- **全量 CTest**：**26/26 通过、6506 checks**（C++ 25 项 6402 + Python `tst_onboard_wrapper` 104），`ctest -V -j1` 耗时 37.61 s，0 failed、无 `DBG` 输出；含 `tst_install_tree`、控制中心 8 项、`tst_onboard_wrapper`、`tst_onboard_layout` 1107、`tst_onboard_background`、`tst_skin_store`、`tst_skin_page`、`tst_tray`、`tst_control_center_e2e`、`tst_package_layout`、`tst_i18n`；UOS 上 `python3-gi` 与 Onboard 模块可用，Onboard 包装器回退分支由既有夹具覆盖。日志 `.tmp/uos-transfer/ctest-final-verbose.log`。
- **翻译**：在 UOS 上执行 `cmake --build build-final --target t9-update-translations`，4 份 `.ts` 均 0 新增（installer 399 ×2、settings 666 ×2）；随后用 `/usr/lib/qt5/bin/lrelease` 重建 4 份 `.qm`；解析 XML 确认 0 unfinished、0 obsolete、0 空翻译；执行前后 SHA-256 一致（`.tmp/uos-transfer/ts-final-before.sha`、`ts-final-after.sha`，与 §7 的 4 个哈希一致）；`tst_i18n` 105 checks 通过。
- **真实只读 `--check`**：隔离 `HOME`/`XDG_*` 到 `~/t9-uos/realcheck-final`，保留 DBUS，离屏执行，退出 0；`framework.active=fcitx4`、`requested=auto`、`selected=fcitx4`、`selectionValid=true`；`missingPackages=[librime-data-stroke]`、`ready=false`；诊断计数 blocking 1 / warning 4 / pass 8 / info 4；本次会话 fcitx4 守护进程未运行，故“输入法框架（Fcitx 4）”为提醒项；fcitx4 当前输入法按设计跳过且未调用 `-n`；rime-lua 为手动安装阻塞项，输出无 `fcitx5-rime`/`librime-plugin-lua` 引导。证据 `.tmp/uos-transfer/realcheck-final.json`、`realcheck-final.log`。
- **最终归档与一致性**：归档 `.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz`（15,434,191 字节，230 条 tar 记录/180 个文件，排除 `.git`/`.tmp`/`.agent-teams`，SHA-256 `ae2860f83a5ec7deb09079e329737cfb62cc384a3619af1f2c006af08d65602a`，见同名 `.sha256`）；文件级清单 `.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz.files.sha256` 对 180 个文件逐一与工作树及归档解包核对一致（`FILES_IDENTICAL`、`MANIFEST_VERIFIED`）。
- **旧归档处置**：旧 `.tmp/uos-transfer/t9-uos-final.tar.gz`（SHA-256 `079fff38db3e8d72c0ed7d06eba5fefbde2ddefdccfecd96a9bce21b30ce9dae`，2026-12-22 23:17）与最终工作树存在 19 个文件的中间态差异（settings `main.cpp`/`settings_store.cpp`、skin/settings 测试、2 份安装器 `.ts`、8 份文档、两份 README），已改名为 `t9-uos-intermediate-20261222-2317.superseded.tar.gz`，并写 `t9-uos-intermediate-20261222-2317.SUPERSEDED.md` 说明其不得作为最终证据。
- **约束与边界**：`wip/t9-linux-polish-20261222-1717` 与 `master-uos-v20` 均保持开放，无 commit/push/merge；主树仅新增本文件改动；UOS 未构建 `.deb`、未执行真实安装/卸载；未修改共享 `/usr/share/rime-data` 等文件；未拦截、监听或合成键盘事件；仅写隔离 XDG/用户 Rime。真实桌面输入切换、真实 Onboard 窗口/背景渲染与 `gsettings` 持久化、真实 SNI 宿主、皮肤重载渲染、真实 `.deb` 安装与 `lintian`、完整 Rime 部署 E2E 仍未实机验收。

## 11. alpha2 启动台入口修复与双平台验收包重打

用户验收反馈在 Deepin 25 宿主与 UOS 20 测试机安装 alpha1 后启动台不显示三个 desktop 图标。alpha1 只把桌面入口与图标装在 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/entries/{applications,icons}/`，而 Deepin 25/UOS 20 启动台从 `/usr/share/applications/` 与 `/usr/share/icons/hicolor/scalable/apps/` 等标准 XDG 目录枚举应用；同机其他应用均在这些目录有入口或软链。

- **修复**：主树与 `.tmp/uos-v20`（`master-uos-v20`，未提交）新增 `debian/links`，由 `dh_link` 安装 6 条符号链接：3 个 `.desktop` → `/usr/share/applications/`，3 个 SVG → `/usr/share/icons/hicolor/scalable/apps/`，目标均为 `/opt/apps/<appid>/entries/` 下对应文件；版本同步升级为 Debian `0.1.0.0~alpha2-1`（CMake 数值基 `0.1.0.0`、运行时版本 `0.1.0.0~alpha2`、`debian/changelog` 追加 alpha2 条目并保留 alpha1），`debian/control` 描述补充软链说明；`tst_package_layout` 增加 links/alpha2 断言，`tst_settings_ui`、`tst_control_center_e2e` 版本串同步更新；主树与 UOS 的 `README.md`、`docs/packaging.md` 同步更新。未执行 git 写操作。
- **主线构建与测试**：`.tmp/alpha2-main-build` 配置/构建退出 0，CTest **26/26、6342 checks**（`tst_package_layout` 158 checks）。**UOS 20 构建与测试**：在 `~/t9-uos/alpha2-build` 以 `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS=ON T9_BUILD_TESTS=ON`（Qt 5.11.3 / DTK 5.6.16 / `/usr/lib/qt5/bin/lrelease`）配置/构建退出 0，CTest **26/26、6513 checks**（24.63 s；`tst_package_layout` 158、`tst_onboard_layout` 1107、`tst_onboard_wrapper` 104 等全部通过）；UOS 日志 `.tmp/acceptance/uos-alpha2-logs/alpha2-{configure,build,ctest,deb-build}.log`。
- **Deepin 25 验收包**：`.tmp/acceptance/alpha2-deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha2-1_amd64.deb`，11,155,128 字节，SHA-256 `356a33a71a40db387af363fa9129544bdc13d58ada45ad2bae484bc2823fadeb`，已复制 `/home/yxzl/Desktop/`（0644）。解包核验：Version `0.1.0.0~alpha2-1`，Qt 6 / DTK 6 Depends；`md5sums` 全部 OK；6 条 `/usr/share` 软链指向 `/opt/apps/<appid>/entries/` 对应文件；无 setuid；6 份 desktop 经 `desktop-file-validate` 退出 0（installer/settings 仅 `Settings;Utility;` 提示）；证据 `.tmp/acceptance/alpha2-verify-deepin.log`。
- **UOS 20 验收包**：`~/t9-uos/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha2-1_amd64.deb`（本地副本 `.tmp/acceptance/alpha2-uos/`），11,096,756 字节，SHA-256 `a4a79bfbf1ce6520770d2550b38f24245d5b339ae85a4e0b112247a86bcf8c3f`，已复制 `/home/uos/Desktop/`（0644）。解包核验：Qt 5 / DTK 5 Depends；`md5sums` 68/68 OK（UOS 中文 locale 输出“成功”）；6 条软链、无 setuid、6 份 desktop 校验通过；版本输出 `t9-installer 0.1.0.0~alpha2（Qt 5 / DTK 5 (5.6.16)）` 与 `t9-settings 0.1.0.0~alpha2`；证据 `.tmp/acceptance/alpha2-verify-uos.log`。
- **边界与遗留**：仅完成包内解包验证，尚未在真实系统执行 `dpkg -i` 安装/卸载、启动台缓存刷新或重启后的图标显示实机验收；alpha1 包仍保留在两台桌面；`wip/t9-linux-polish-20261222-1717` 与 `master-uos-v20` 均未 commit/push/merge。
