# 集成验证报告（DTK 原生界面重构、双分支标题栏收尾、alpha1-2 Rime 部署修复、alpha1-3 fcitx4 运行状态判定修复与证据：控制中心五页、皮肤与颜色、安装器四页向导、Onboard 布局/包装器、随包 Rime Lua 运行库与打包）

本文记录小白 T9 Linux 从 DTK 原生界面重构（§3–§12）、alpha1-1（§14）、alpha1-2 Rime 部署修复（§15）、alpha1-3 fcitx4 运行状态判定修复（§16）到 **UOS 控制中心全量审计修复（§17）** 的验证与历史证据。当前最终 Debian 包版本为 `0.1.0.0~alpha1-3`（运行时/`version.h`/`--version` 仍 `0.1.0.0~alpha1`，为既定设计；alpha1-2/alpha1-1/alpha2 为历史口径，仅保留在历史小节与旧包记录中）。当前结论：主树 Deepin 25 与 UOS 20 原机 172.16.83.128 工作树（`.tmp/uos-v20`，`master-uos-v20`，fcitx4 / Qt 5.11.3 / DTK 5.6.16）均在 alpha1-3 代码基础上完成本轮全量审计修复并干净构建，全量 CTest **28/28**（主树/Deepin 25 7220 checks：C++ 6956 + wrapper 264；UOS 20 原机 7329 checks：C++ 7065 + wrapper 264，含 `tst_window_platform` 42；见 §17）；UOS 20 原机完成真实 DDE 拉起 `/usr/bin/fcitx -d 2` + `/usr/bin/fcitx-remote` status 1/exit 0、`fcitx-remote -r` exit 0 与 status0 夹具复现工单 `exit 0 + stdout=0` 现场（探针 `fcitx4_isRunning=true`、`t9-installer --check --json` framework pass、真实 Rime 配置哈希未变，见 §16.3）；两树真桌面均只见一条 DTK 标题栏（Deepin 25 走 DXCB、UOS 20 显式加载 DXCB 插件，见 §13）；两树 9 张交付截图均于 2026-12-24 重拍（主树 t7 真桌面 DXCB、UOS t3 真桌面，哈希/尺寸见 §3.5、§13.3；alpha1-2 与 alpha1-3 均未重拍，界面结构未变）；两树 8 份 `.ts` 均为 0 unfinished / 0 obsolete / 0 空翻译（本轮 t5 按最终代码复核 `lupdate -no-obsolete` 与 `lrelease`，见 §17.4）；最终 alpha1-3 包已由 T3（UOS 20 原机，12,100,532 B，`f6e0c206…0daf`）与 T4（Deepin 25，12,167,928 B，`14dec235…b26f0`）构建并独立校验（§16、`docs/packaging.md` §5）。历史记录保留：alpha1-2 Rime 部署事务验证（§15）、t8/t16/历史 t17/t19、alpha2、alpha1-1 两包、旧 alpha1 t3 旧规则包/t2 attempt2 失败与 t5/t6/t7/t2–t16 界面重构（§5、§7、§10–§14），历史计数（26 项 / 6257 / 6335 / 6506 / 27 项 / 6843 / 7014 / 6885 / 7056 / alpha1-2 7028 / 7189 checks）以各自小节标注为准。所有构建、测试、截图与临时文件只写入 `.tmp/`（UOS 临时目录在其用户工作目录）；未执行 `git commit`/`push`/`merge`，也未在真实系统执行安装/卸载。

## 1. 结论摘要

| 项目 | 结果 | 证据 |
| --- | --- | --- |
| **当前轮次最终构建与 CTest（t27 / t26，2026-12-28，当前见 §17）** | 主树 Deepin 25 `.tmp/uos-control-center-audit/verify/deepin-build-fc03-r3` 全新 Unix Makefiles/Qt6/DTK6 `TRANSLATIONS=ON` 构建与 CTest **28/28、7220 checks**（C++ 6956 + wrapper 264，15.18 s；`tst_install_service` 独立 291 checks）；UOS 20 原机 172.16.83.128 Ninja/Qt5/DTK5 `TRANSLATIONS=ON` 127/127 目标、显式会话 D-Bus 下 CTest **28/28、7329 checks**（C++ 7065 + wrapper 264，19.71 s）；F-C03 真实产品链路安装器按 librime 版本适配 schema、1.4.0 零 invalid key binding，F-C08 消除 F1、F-C13/F-C14 真桌面通过 | §17；`.tmp/uos-control-center-audit/verify/{deepin/final-report-after-fc03-r3.md,uos/final-report-after-fc03.md}` |
| DTK 原生界面重构（t2/t3/t4；t14/t15/t16 收尾） | 控制中心五页：`DMainWindow` 200 px 原生侧栏、统一 `window_chrome` 标题栏（标题/菜单键；仅 DXCB/offscreen/minimal 退出嵌入，见 §13.1）、T9 页 `T9CheckBox` 删除改用 `DSwitchButton`（配 `DLabel` 标题与可见“已开启/已关闭”状态）、`DRadioButton`/`DSpinBox`/`DFrame`；皮肤页 `DStyledItemDelegate` 主题列表、10 项 fcitx5 classicui 安全颜色键（`DLineEdit` + `DColorDialog` + 重置、预编辑与菜单实时预览）、`DFileDialog`、图片组 fill 同步；诊断页 `DStyledItemDelegate` 按级别着色与 7 个修复动作；关于页短标签“项目官网/上游仓库”。安装器四页：`DMainWindow` + `DTabBar`、`DListView`+`DStandardItem`+`DStyledItemDelegate`、`DTextEdit`、`DFrame`、`DDrawer`（`DCommandLinkButton` 切换、6 个 `DSwitchButton`）、`DSuggestButton`/`DWarningButton`、`QScrollArea`、默认 940×760；无自定义 QSS，objectName/信号槽/设置写入/离线禁用逻辑保持不变 | §12；`tst_settings_ui` 486、`tst_t9_settings_page` 467、`tst_skin_page` 664、`tst_installer_offscreen` 101/108（当前计数见 §17） |
| 标题栏收尾（t17，2026-12-24） | 双分支统一 `window_chrome`/`window_platform`/`app_identity`：DTK5 仅在 `QT_QPA_PLATFORM` 为空或主平台 `xcb` 时 `loadDXcbPlugin()`（DTK6 不调用）；`setEmbedMode(false)` 仅用于 DXCB 或 offscreen/minimal，普通 xcb 保持默认嵌入以避免叠加 WM 标题栏；菜单键可见（关于/退出）、主题子菜单隐藏；图标先按前缀 `<appDir>/../share/icons` 主题查找再回退 SVG；`tst_window_platform` 42 checks；两树相关源码逐字节一致 | §13；`linux/{include/t9linux,src}/{window_chrome.h,window_platform.*,app_identity.*}`、`linux/tests/tst_window_platform.cpp` |
| 主树全量构建与 CTest（alpha1-3，历史） | `.tmp/fcitx4-fix/deepin` 全新配置/构建（Qt 6.8.0 / DTK 6.7.52，RelWithDebInfo，`T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON`，Unix Makefiles，Qt6 lupdate/lrelease）退出 0；CTest **28/28、7054 checks**（C++ 27 项 6790 + Python 包装器 264）；Deepin 25 真桌面标题栏/侧栏/安装器与 9 张截图见 §13.2（alpha1-3 未重拍） | §3.1、§3.5、§13.2、§16.2；`.tmp/fcitx4-fix/deepin/`、`.tmp/fcitx4-fix/deepin/report.md` |
| 主树历史终验（t5，2026-12-23） | `.tmp/t5-deepin-build` 干净配置/构建退出 0（4 条既有告警，最终增量 0 条告警）；当时 CTest 27 项全部通过、6843 checks（C++ 26 项 6579 + 包装器 264），14.55 s；`DApplication` 样式探针 `style=chameleon`；已被 t17 收尾结果取代 | §10、§12；`.tmp/t5-deepin-configure.log`、`.tmp/t5-deepin-ctest-final.log`、`.tmp/t7-main-ctest-verbose.log` |
| UOS 20 原机全量构建与 CTest（alpha1-3，历史） | 原机 `uos@172.16.83.128` `.tmp/uos-v20` 以 `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON`、Qt5/DTK5、Ninja 干净构建（Qt 5.11.3 / DTK 5.6.16，fcitx4）；CTest **28/28、7215 checks**（C++ 27 项 6951 + 包装器 264）；真实 DDE fcitx4 运行状态/重载与 status0 夹具复核（§16.3）；真桌面 DXCB extents `1,1,1,1` 单标题栏、五页/四页与高级选项核验（t17 收尾 §13.3）；9 张截图保留 t17 重拍图（alpha1-3 未重拍） | §3.1、§7、§13.3、§16.2–§16.3；`.tmp/fcitx4-fix/uos/`、`.tmp/fcitx4-fix/uos/report.md` |
| UOS 20 历史终验（t6，2026-12-23） | `.tmp/uos-v20`（`master-uos-v20`，未提交）干净构建 123/123 目标（Qt 5.11.3 / DTK 5.6.16，fcitx4）；当时 CTest 27 项全部通过、7014 checks（C++ 26 项 6750 + 包装器 264），17.95 s；真桌面核验五页与四页（含高级选项），1.25× 通过；9 张 UOS 截图已由 t17 新图取代 | §7、§12；`.tmp/uos-transfer/t6-clean-*.log`、`.tmp/t6-clean-ctest.log` |
| 翻译与文档（alpha1-3 t5，历史；本轮 t5/t8 见 §17） | 两树按 alpha1-3 最终代码复核 `lupdate -no-obsolete`（主树 chroot Qt6 `.tmp/toolchain/bin/t9-lupdate`；UOS 树 Qt5 等价流程）与 `lrelease`：活动条目以各树 `.ts` 为准（主树 `t9-settings` 709 ×2、`t9-installer` 396 ×2；UOS settings 721 ×2、installer 411 ×2）；8 份 `.ts` 均 0 unfinished / 0 obsolete / 0 vanished / 0 空翻译；t1 未新增 `tr()` 字符串，活动条目集不变；`lrelease` 两树各生成 4 个 `.qm`；`tst_i18n` 105 通过；双树 README 与 `docs/` 按 alpha1-3 同步并清理与 UOS 20 已验证事实矛盾的旧措辞 | §3.3、§16.5；`linux/translations/*.ts`、`.tmp/uos-v20/linux/translations/*.ts`、`.tmp/fcitx4-fix/docs/` |
| Onboard 布局与自动部署（t10） | 布局 **32 键**（工具栏 `settings`/`move`/`hide`、候选行 9、九宫格/方向键/确认）；`t9-onboard` 启动前将随包 `.onboard/.svg` 原子部署到 `$XDG_DATA_HOME/onboard/layouts/`（拒绝符号链接、仅写用户目录、失败告警并回退系统布局），不写 `/usr/share/onboard`；UOS 真桌面拖动 `move` 按钮窗口 (455,570)→(535,620) | §3.6、§7；`tst_onboard_layout` 1160、`tst_onboard_wrapper` 264；`.tmp/t10-{before,after,verified}.png`、`.tmp/uos-transfer/t10-onboard3.log` |
| 随包 Rime Lua 运行库（t11） | `linux/vendor/rime-lua/` 随包 librime 1.4.0 + librime-lua（d284336）+ Lua 5.3.6 + fcitx-rime 0.3.2，安装到 `<prefix>/lib/t9linux/rime-lua/`，运行期仅部署到用户 `$XDG_CONFIG_HOME/fcitx/lib` 与标记 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json`；UOS 实机 probe9 验证 emoji/编码提示/选词记忆/短语组合通过、无 Lua error；安装器 `--check` 17 项（通过 9、提醒 4、阻塞 0、信息 4）；UOS `.deb` 重建 12,068,040 B（sha256 `4728eeb1…4264e`），包内哈希与 manifest 一致 | §7、§12；`linux/vendor/rime-lua/`、`.tmp/uos-transfer/final-manifest-check.log`、`.tmp/uos-transfer/t11-librime-build1.log` |
| 许可证（t12） | 全仓统一 `GPL-3.0-or-later`，根 `LICENSE` 为官方 GPLv3（SHA-256 `3972dc97…b36986`）；主树与 UOS 各 109 个 SPDX 文件头一致；`debian/copyright`、README、关于页/翻译/测试与 `docs/licensing.md` 同步 | §12；`docs/licensing.md`、`LICENSE` |
| 交付截图（9 张 ×2） | 主树：2026-12-24 t7 以 `.tmp/t20-build` 最终二进制在 Deepin 25 真桌面（DXCB、`QT_SCALE_FACTOR=0.8`、隔离 XDG 夹具副本）重拍并目检（安装器 4 张 940×760、控制中心 5 张 1000×780，单条 DTK 标题栏含绿色/蓝色图标、居中标题、菜单键与窗口按钮；t2 初版 offscreen 图与 t5 旧哈希全部被替换）；UOS 工作树：t3 在 UOS 20 真桌面、生产前缀下重拍（同尺寸，9 张哈希与 t6 全部不同，保留 F1）；两树哈希/字节/尺寸见 §3.5 与 §13.2–§13.3，逐项与 t7/t3 `hashes.tsv` 一致 | §3.5、§13；`docs/images/`、`.tmp/t17-verify-deepin/hashes.tsv`、`.tmp/t17-verify-uos/hashes.tsv`、`.tmp/t17-repair/` |
| 安全合规静态扫描 | `linux/`、`scheme/` 零命中；25 处命中行全部位于 `docs/`/`README.md` 的禁止性说明或上游行为描述 | §3.4 |
| Debian 打包（最终 alpha1-3，2026-12-26） | 两树 `debian/changelog` 顶层新增 `0.1.0.0~alpha1-3` 条目（两树哈希一致 `f89b5345…1c01`），`tst_package_layout.cpp:358` 包版本断言 alpha1-3、`:356` 运行时断言保持 alpha1；`debian/rules`（`e3199935…c94661`）与 `debian/links`（`b9142b1c…4046`）两树未改；Deepin 25 包 12,167,928 B、SHA-256 `14dec235…b26f0`（T4，Version/Architecture/6 软链/4 QM/3 二进制/Depends 无 UOS-only 依赖泄漏，`verify-deepin.sh` 14 断言通过）；UOS 20 原机包 12,100,532 B、SHA-256 `f6e0c206…0daf`（T3，原机构建+校验 6/6）；`--version` 均 `0.1.0.0~alpha1`（预期元数据差异）；均未真实安装/卸载、无 `lintian`；历史 alpha1-2 两包（Deepin 12,161,568 B `f04aa556…`、UOS 12,100,996 B `53200a12…`）、alpha1-1 两包、UOS t3 旧规则包与 alpha2 中间包仅历史 | §16.4、`docs/packaging.md` §5；`.tmp/fcitx4-fix/deepin/`、`.tmp/fcitx4-fix/uos/pkg/`、`.tmp/fcitx4-fix/{deepin,uos}/report.md` |
| 真桌面限制与已知问题 | 两树标题栏已真桌面验证（§13）；真实输入/切换、Onboard 弹窗、托盘宿主、皮肤重载、真实 `.deb` 安装/卸载仍未实机验收（§8、§17.7）；UOS 20 深色主题未验证、1.5× 未测；**历史已知问题 F1 已由本轮 F-C08 消除**（UOS 20 实机对比度 5.57–19.77:1，见 §17.5）；F-C03 安装器按版本适配用户 schema 模板与受管 custom.yaml，librime 1.4.0 零 invalid key binding（§17.3） | §8、§13.3、§17.3、§17.5、§17.7；`.tmp/uos-control-center-audit/verify/uos/final-report-after-fc03.md` |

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

t5 终验（历史）在 `.tmp/t5-deepin-build` 以干净缓存配置/构建（配置日志 `.tmp/t5-deepin-configure.log`：GCC 12.3.0、Qt 6 / DTK 6（6.7.52）、`Dtk6::Core`、版本 `0.1.0.0~alpha2`、GUI 使用 Qt6::Widgets 与 Dtk6::Widget、lrelease `/usr/lib/qt6/bin/lrelease`；完整构建日志 `.tmp/t5-deepin-build.log`（4 条既有告警，既有 `tst_transaction` 2 条及 `mainwindow.cpp` missing-field-initializers 2 条），最终增量构建 `.tmp/t5-deepin-build-final2.log`（0 条 warning、全部目标 Built）。命令同上面的 t16 流程，构建目录换为 `.tmp/t5-deepin-build`；`tst_installer_core` 的只读目录断言同样以 `setpriv --bounding-set=-dac_override` 运行。`t9-settings`/`t9-installer` 使用 `Dtk::Widget::DApplication`，样式探针 `.tmp/t5-probe-dappstyle.cpp` 输出 `style=chameleon`。

UOS 20 干净构建（历史 t6）在远端 `~/t9-uos/t6-build-clean` 以 `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS=ON T9_BUILD_INSTALLER=ON T9_BUILD_TESTS=ON T9_BUILD_TRANSLATIONS=ON T9_INSTALL=ON`（Qt 5.11.3 / DTK 5.6.16、`/usr/lib/qt5/bin/{lrelease,lupdate}`、Ninja）配置/构建，日志 `.tmp/uos-transfer/t6-clean.sh`、`t6-clean-configure.log`、`t6-clean-build.log`，123/123 目标、configure/build 退出 0（见 §7）。

t17 收尾（2026-12-24）在全新目录 `.tmp/t20-build`（主树）与远端 `~/t9-uos/t20-build`（UOS 20）以最终代码重配置/构建（t1）：主树日志 `.tmp/t17-finalize/logs/{configure-main,build-main,ctest-main}.log`，UOS 日志 `{configure-uos,build-uos,ctest-uos}.log`，构建与测试逐项日志 `.tmp/t17-docs/logs/`。主树构建 4 条既有告警（`linux/tests/tst_transaction.cpp:192`、`:200` 的 `hex escape sequence out of range`；`linux/settings/src/mainwindow.cpp:60/:275` 的 `missing initializer for member 't9::ProbeOptions::appDir'`）；UOS 构建另有 DTK 5.6.16 对 `DApplication::loadDXcbPlugin()` 的弃用告警（`linux/include/t9linux/window_chrome.h:36`，12 条；DTK5 唯一可用入口，见 §13.1）。t8/t16/历史 t17 的新鲜构建只有 `tst_transaction` 2 条既有告警；均与本轮改动无关。

- 测试执行说明：chroot 内进程为 uid 0，`tst_installer_core.cpp:426-427` 的只读目录权限断言会被 root 绕过，直接以 root 运行时该测试 2/302 失败（与 t15 记录一致）；以 `setpriv --bounding-set=-dac_override` 去除 DAC 覆盖后 28/28 通过（两树一致）。该处理仅影响测试运行方式，不改变产品逻辑。`tst_onboard_wrapper` 是 Python 脚本测试（由 `find_program(python3)` 注册，`PYTHONDONTWRITEBYTECODE=1`、`TIMEOUT 180`），其余为 C++ 测试；界面测试在 CTest 中设置 `QT_QPA_PLATFORM=offscreen` 与 `T9_TEST_TMP`。

## 3. 构建、测试与文档一致性

### 3.1 alpha1-3 历史全量 CTest（主树 28/28、7054 checks；UOS 20 原机 28/28、7215 checks；当前见 §17）

历史结果（alpha1-3，2026-12-26；本轮最终计数见 §17）：主树 `.tmp/fcitx4-fix/deepin` 上 `.tmp/fcitx4-fix/deepin/logs/ctest-verbose.log`（`-V`）**28/28 通过、7054 checks**（C++ 27 项 6790 + 包装器 264）。UOS 20 原机 172.16.83.128 `.tmp/uos-v20`（`TRANSLATIONS=ON`，Qt5/DTK5 Ninja）**28/28 通过、7215 checks**（C++ 27 项 6951 + 包装器 264）。逐项 `PASS <name> (<n> checks)` 日志见 `.tmp/fcitx4-fix/impl/ctest-verbose.log`、`.tmp/fcitx4-fix/deepin/logs/ctest-verbose.log` 与 `.tmp/fcitx4-fix/uos/ctest-verbose.log`；`tst_window_platform` 两树均 42。UOS 与主树平台差异计数（alpha1-3）：`tst_environment` 109（主树 93）、`tst_dependency_installer` 82（主树 78）、`tst_settings_core` 328（主树 276）、`tst_installer_core` 404（主树 322）、`tst_installer_offscreen` 108（主树 101）；其余测试计数一致（`tst_rime_patch` 197、`tst_install_service` 250、`tst_package_layout` 162）；`tst_fcitx_controller` 新增 fcitx4 `exit 0 + 0/1/2` 与空/未知输出回归覆盖。历史 alpha1-2（主树 7028 / UOS 7189 checks，§15）与更早计数保留在各自小节。

历史记录：alpha1-2 主树 `.tmp/t0-uos-rime/deepin/build` 28/28、7028 checks 与 UOS 真机 28/28、7189 checks（§15.2）；t17 收尾主树 `.tmp/t20-build` 28/28、6885 checks 与 UOS `~/t9-uos/t20-build` 28/28、7056 checks（§13.2/§13.3）；t5 在主树 `.tmp/t5-deepin-build` 运行 27 项全部通过、6843 checks（`-V` 15.60 s）；t6 在 UOS `~/t9-uos/t6-build-clean` 运行 27 项全部通过、7014 checks（`-V` 18.32 s）；t8/t16/历史 t17/t19 的 26 项 / 6257 / 6335 / 6506 见 §10。本段计数为 alpha1-3 历史基线；本轮最终计数见 §17。

| 分组 | 测试 | 主树 checks（alpha1-3 历史） | UOS checks（alpha1-3 历史） | 覆盖摘要（本轮最终计数见 §17） |
| --- | --- | ---: | ---: | --- |
| 核心库 | `tst_xdg_paths` | 61 | 61 | XDG/HOME 回退、`XDG_*` 覆盖、fcitx4/fcitx5 用户目录解析与非法路径拒绝 |
| 核心库 | `tst_executables_process` | 87 | 87 | 可执行文件定位、进程启动/环境/输出/退出码 |
| 核心库 | `tst_fcitx_profile` | 112 | 112 | fcitx profile 解析、合并、保留未知段与键 |
| 核心库 | `tst_rime_patch` | 197 | 197 | `default.custom.yaml` 合并、保留用户键/注释、模板跳过；`analyzeSharedSchemaList`/`schemaFileExists`/`listedSchemaIds`/`effectiveSchemaList`/`mergeEffectiveSchemaList` 显式 `schema_list` 合并（§15） |
| 核心库 | `tst_transaction` | 166 | 166 | 事务清单、备份、原子写入、失败回滚与恢复 |
| 核心库 | `tst_environment` | 93 | 109 | 系统、Qt/DTK、fcitx、librime、Onboard、Rime 资源探测 |
| 核心库 | `tst_fcitx_controller` | 140 | 140 | fcitx5 运行判定、重载、输入法切换、空段过滤；fcitx4 命令构造与 `exit 0 + 0/1/2` 运行中/仅非 0 退出码未运行/空与未知输出无法确认回归（§16.1） |
| 核心库 | `tst_onboard_adapter` | 80 | 80 | Onboard 发现、布局安装/移除、启动命令与 `t9-onboard` 包装器优先选择 |
| 核心库 | `tst_onboard_layout` | 1160 | 1160 | `xiaobai-t9.onboard` 与 SVG 32 键结构、`move` 工具栏键、候选行、几何一致性（§3.6） |
| 核心库 | `tst_window_platform` | 42 | 42 | DXCB 插件允许矩阵（空/主平台 `xcb`/显式 `offscreen`/`minimal`/`wayland`/`dxcb`）、原生标题栏平台判定（DXCB/offscreen/minimal）、前缀图标主题路径与 SVG 回退解析（§13.1） |
| 核心库 | `tst_rime_deployer` | 117 | 117 | `rime_deployer` 命令构造、执行、超时与失败 |
| 核心库 | `tst_rime_runtime` | 84 | 84 | 随包 Rime Lua 运行库发现、manifest 校验、用户目录部署/回退与符号链接拒绝 |
| 核心库 | `tst_dependency_installer` | 78 | 82 | 缺失包建议（双路径：显式 `missingSchemaIds`/自动 `analyzeSharedSchemaList`）、UOS→`librime-data-*`/Deepin→`rime-data-*` 映射与 luna 别名、去重、未知 schema 跳过、包名校验、`pkexec` 命令构造与回退（§15） |
| 核心库 | `tst_install_service` | 250 | 250 | 隔离 XDG 安装/卸载事务、方案复制、显式 `schema_list` 合并（保留注释/其它 patch 键、移除 `schema_list/+`、幂等、共享目录哈希不变）、profile 合并、部署/重载、失败回滚（§15） |
| 核心库 | `tst_i18n` | 105 | 105 | 语言标签优先级、翻译目录与 `T9_SYSROOT`、zh_CN/en_US `.qm` 加载、应用身份与三入口名称 |
| 资源/打包 | `tst_package_layout` | 162 | 162 | `debian/` 元数据、`debian/links` 6 条软链、vendor patch/copyright（GPL-3.0-or-later）、`/opt/apps` 布局、3 桌面入口/3 图标、绝对 Exec |
| 包装器 | `tst_onboard_wrapper` | 264 | 264 | `t9-onboard` 路径解析、PNG 校验、背景加载、系统 `onboard` 定位、布局自动部署、绘制辅助、补丁安装与回退 e2e |
| 控制中心 | `tst_settings_core` | 276 | 328 | 设置读取/异常值提示/校验/合并写入、T9 受管键往返、诊断、Onboard 与输入法命令构造、离线/无框架；26 字母映射与回归 |
| 控制中心 | `tst_settings_ui` | 475 | 475 | DTK 外壳与五页（`DMainWindow`/`DTitlebar`/统一 `window_chrome` 标题栏）、导航与按钮状态、点击路径、写保护、托盘降级、截图、源码约束、无 `T9CheckBox` |
| 控制中心 | `tst_t9_settings_page` | 464 | 464 | `DSwitchButton`/`DRadioButton`/`DSpinBox` 与设置双向映射、19 组模糊音、`page_size` 边界、分隔符/方向/多一码、事务应用/恢复默认、离线与失败展示 |
| 控制中心 | `tst_skin_store` | 1009 | 1009 | classicui 键级补丁、预设/发现/应用/副本/删除/重置/保存编辑、事务回滚、外部变更、`.t9skin` 导入导出、重载状态 |
| 控制中心 | `tst_skin_page` | 664 | 664 | `DStyledItemDelegate` 列表与自适应高度、10 项颜色编辑（`DLineEdit`/`DColorDialog`/重置/非法输入拦截/预编辑预览）、图片组 fill 同步、三态与自定义 PNG、二次确认、导入导出拒绝、背景 |
| 控制中心 | `tst_onboard_background` | 153 | 153 | 背景路径解析、PNG 校验、符号链接/超限/目录拒绝、原子替换失败保留旧文件、权限 0600/0700、缩略图 |
| 控制中心 | `tst_tray` | 158 | 158 | SNI/DBusMenu 对象与属性、菜单布局/事件、Onboard 显示/隐藏/切换、Watcher/Host 迁移、无总线降级、`stop()` 注销 |
| 控制中心 | `tst_control_center_e2e` | 71 | 71 | 真实 `t9-settings` 进程：五页 `--page`/未知页退出 2、`--screenshot` 1000×780 互异、离线不写 XDG、zh/en 帮助与渲染、夹具回放（§3.2） |
| 安装器 | `tst_installer_core` | 322 | 404 | 安装器选项/check JSON/事务安装、卸载、回滚、依赖与失败路径（含缺失 schema 方案包映射）；UOS fcitx4 适配 |
| 安装器 | `tst_installer_offscreen` | 101 | 108 | 离屏四页、统一标题栏配置断言（“标题栏显示标题内容”）、6 个 `DSwitchButton`、940×760 PNG、自检、隔离安装/卸载（§3.7） |
| 安装器 | `tst_install_tree` | 137 | 137 | 统一构建 `cmake --install` 前缀：3 程序、方案 22 文件、Onboard 2 文件、4 个 `.qm`、3 图标/3 桌面入口、前缀内 `--check` 与 `--screenshot` |

### 3.2 控制中心行为契约与页面

- 页面注册：`linux/settings/src/main.cpp` 在 `SettingsWindow` 中依次注册 `status`（状态概览）、`t9`（T9 设置）、`skin`（皮肤）、`diagnose`（诊断与修复）、`about`（关于）；`--page` 取值 `status|t9|skin|diagnose|about`，未知页面输出 `Unknown page: <name> (choices: status, t9, skin, diagnose, about)` 并以退出码 2 结束、不渲染窗口；`--lang auto|zh_CN|en_US` 与 `--offline`、`--screenshot <路径>` 由命令行解析。旧 `pages.{h,cpp}` 已删除，主窗口与测试均不再引用（`tst_settings_ui` 断言 `pages.h` 不存在）。
- DTK 原生界面（t2/t3/t15/t16）：`SettingsWindow` 使用 `DMainWindow`（200 px 原生侧栏、统一 `window_chrome::configureTitlebar`：标题/图标/菜单键；仅在 DXCB 或 offscreen/minimal 退出嵌入，普通 `xcb` 保持默认嵌入，见 §13.1）；状态页/诊断页/关于页使用 `DPushButton`/`DCommandLinkButton`；T9 页以 `DSwitchButton` + `DLabel` 标题与可见“已开启/已关闭”状态标签替换原自绘 `T9CheckBox`（`t9_check_box.h` 已删除，翻译上下文仍沿用），`fuzzGroup_` 双布局修复；皮肤页主题列表使用 `DStyledItemDelegate`、颜色编辑使用 `DLineEdit`/`DColorDialog`、文件选择使用 `DFileDialog`；诊断列表使用 `DStyledItemDelegate` 并按级别着色；关于页链接显示短标签“项目官网/上游仓库”。无自定义 QSS；objectName、信号槽、设置写入与离线禁用逻辑保持不变。
- `tst_control_center_e2e`（alpha1-3 历史 71 checks，本轮 80 checks，真实进程）：在 `T9_TEST_TMP` 下的隔离 XDG 与 `offscreen` 平台运行构建出的 `t9-settings`，回放可提交夹具 `linux/settings/tests/fixtures/control-center-xdg/`（合成的 fcitx5 `profile`、`classicui.conf`、Rime `default.custom.yaml`/`xiaobai_simp.schema.yaml`、Onboard `xiaobai-t9.onboard` 与 `sysroot/etc/os-release`）。覆盖：帮助文本页面清单、`--page` 五页均可截图且五份 PNG 摘要互不相同、默认页面可截图、未知页面退出码 2、非法截图路径报错、离线截图前后隔离 XDG 无新增/变更文件且不执行外部命令、`zh_CN`/`en_US` 下帮助/错误/界面渲染随翻译目录切换（构建启用翻译时）、夹具内容按只读方式重放。
- 设置页与皮肤页的控件/状态契约由 `tst_t9_settings_page`、`tst_skin_page` 在离屏 GUI 下逐项验证（见 §3.1 表）；托盘的 SNI/DBusMenu 协议另在早期私有 `dbus-daemon` 夹具中完成 104 项一次性联调（脚本未入库；入库测试为 `tst_tray` 158 checks）。
- 关于页展示范围（状态概览、T9 设置、皮肤、诊断修复、关于、内置托盘；部署安装器；不迁移 Weasel 本体/`t9s2t`/`ceui`/`t9skin`；用户 XDG 约束）、GPL-3.0-or-later 许可证与应用标识 `cn.org.huansoft.xiaobai-t9-ime`，截图见 §3.5。

### 3.3 国际化与文档一致性

- `.ts` 源位于 `linux/translations/`。**本轮最终翻译同步见 §17.4**（主树 settings 722×2 / installer 396×2；UOS settings 731×2 / installer 411×2；0 unfinished/obsolete/空翻译）。以下为 alpha1-3 历史记录：alpha1-3 t5（2026-12-26）在两树按最终代码复核 `lupdate -no-obsolete`/`lrelease`：主树在 chroot 内用 `.tmp/toolchain/bin/t9-lupdate`/`t9-lrelease`（即 `/usr/lib/qt6/bin/{lupdate,lrelease}`），UOS 树用 Qt5 等价流程；日志 `.tmp/fcitx4-fix/docs/logs/`。t1 未新增 `tr()` 字符串（仅修改注释与 QStringLiteral 错误文案），活动条目集与 `.ts` 完全一致（新增 0 / 移除 0）；活动条目与状态以各树 `.ts` 为准（主树 `t9-settings` 709 ×2、`t9-installer` 396 ×2；UOS settings 721 ×2、installer 411 ×2）；8 份均为 **0 unfinished / 0 obsolete / 0 vanished / 0 空翻译**。`lrelease` 两树各成功生成 4 个 `.qm`；`tst_i18n` 105 checks 在两树 28/28 CTest 中通过。历史 alpha1-2 t5、t4/t17 复核记录见下方与 §13.4、§15.5。
- `lupdate` 以 `-no-obsolete` 运行（源清单见 `linux/CMakeLists.txt`）；运行时不搜索 cwd/源码树，仅 `$T9_I18N_DIR` 或 `<appDir>/../share/t9linux/i18n`；`tst_i18n` 105 checks 覆盖语言选择与加载。新增与更新的翻译由代理按上下文补齐，未经母语审校；界面文案走 `tr()`/UTF-8，但 CLI/stderr 内部诊断日志仍有中文 `QStringLiteral` 未纳入翻译范围（见 §17.7 与队长 i18n 裁决）。
- 更早历史 t7（2026-12-23）在双分支完成翻译补齐与文档同步（当时主树 settings 709、installer 394；UOS settings 721、installer 409；`lrelease` 主树 `.tmp/t5-deepin-build/translations/`、UOS `.tmp/t7-verify/uos-qm/`）；t17 无新增文案，只复核提取/发布与测试；alpha1-2 t5 按最终代码补齐新增字符串译文并复核 0 unfinished/obsolete/空翻译。
- 文档同步范围（双树，t4/t17/alpha1-2 t5/alpha1-3 t5；本轮 t8 见 §17.6）：`README.md`、`docs/verification.md`（§1–§3、§7–§9 与 §13、§15 为当前结论；§10–§12、§14 标为历史）、`docs/control-center.md`、`docs/installer.md`、`docs/core-library.md`、`docs/tool-mapping.md`、`docs/packaging.md`、`docs/licensing.md`、`docs/rime-audit.md`、`docs/skin-audit.md`、`scheme/README.md` 按实查结果校对；UOS 工作树保留 fcitx4 专有内容（fcitx4 栈缺失包映射、Qt5 构建差异）与 Qt5/DTK5 说明，未机械覆盖。
- 表述清理：`README.md`、`docs/` 对被禁用的旧项目称谓（含带括号写法）0 命中；`tst_settings_ui.cpp` 仅保留 4 处否定性断言。旧 `T9CheckBox`/自绘控件描述已从文档移除（源码中 `t9_check_box.h` 亦已删除）；旧标题栏表述（无条件 `setEmbedMode(false)`、菜单键隐藏、缺图标）已按 §13.1 统一修正。
- 关键数字统一口径（alpha1-3 历史；本轮当前口径见 §17）：主树/Deepin 25 CTest 28 项 / 7054 checks（C++ 6790 + wrapper 264）；UOS 20 原机 28 项 / 7215 checks（C++ 6951 + wrapper 264）；`tst_window_platform` 42；安装器方案 `manifest.json` 22 条目、可安装负载 21 个、界面“文件数: 21”；隔离安装事务 25 个路径；Onboard 布局 32 键；交付截图 9 张 ×2（安装器 4 + 控制中心 5）。历史 alpha1-2 的 7028 / 7189（§15）、t17 收尾的 6885 / 7056 与 t8/t16/历史 t17/t19 的 26 项 / 6257 / 6335 / 6506、t5/t6 的 27 项 / 6843 / 7014 保留在 §10、§12、§13。

### 3.4 安全合规静态扫描

- 扫描命令（`linux/`、`scheme/`、`docs/`、`README.md`，排除 `build*`）：模式 `evdev|uinput|/dev/input|XRecord|XGrabKey|XTest|xdotool|ydotool|wtype|keyd|kanata|interception|hwdb|setxkbmap|xmodmap|libinput|WH_KEYBOARD_LL|WH_MOUSE_LL|键盘钩子|按键注入|按键合成|模拟输入`。结果：**25 处命中行全部位于 `docs/` 与 `README.md`**（按匹配行计：tool-mapping 11、README 5、verification 3、core-library 2、control-center/installer/rime-audit/skin-audit 各 1），均为“不拦截/不监听/不合成”的约束说明、上游 Windows 行为审计或“不迁移”说明；**`linux/` 与 `scheme/` 零命中**。
- 仓库脚本仅 3 个：`linux/scripts/build.sh`（构建）、`linux/scripts/stage-apps-layout.sh`（打包目录布局/Exec 改写/校验）、`linux/scripts/t9-onboard`（软键盘启动器）；测试脚本 `linux/tests/tst_onboard_wrapper.py` 只写 `T9_TEST_TMP`。`t9-onboard` 定位并 `exec` 系统 `onboard`，启动前把随包布局部署到用户 `$XDG_DATA_HOME/onboard/layouts/`，在用户要求背景时通过 Onboard 自身窗口模块绘制背景并原样透传参数，不读取 `/dev/input`、不挂钩、不注入/合成按键；无背景时等价于系统 `onboard`。没有任何全局键盘钩子、事件拦截/重写/合成、NumLock/CapsLock 切换、系统键盘布局改写或 `pkexec` 按键映射代码。
- `strace` 未用于追踪真实系统调用；静态扫描覆盖实现、配置、脚本与夹具。构建产物/包内无 setuid/setgid（`dpkg -c` 核对，见 §5），无 `/usr/share/rime-data`、`/etc`、`/usr/lib/debug` 写入。
- 宿主只读不变量：`/run/host/rootfs/usr/share/rime-data/default.yaml` 的 SHA-256 为 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`，t8/t14/t16/t18/t19/t5/t6/t7 与 t17 收尾（t1–t4）各阶段复核一致，未修改。构建/测试/截图/翻译/打包的全部写入位于仓库 `.tmp/`（UOS 写入其用户工作目录 `~/t9-uos`）或 `T9_TEST_TMP`；随包 Rime Lua 运行库仅部署到用户目录，不写系统库目录。

### 3.5 GUI 截图与夹具

交付截图位于 `docs/images/`（9 张）。说明：两树 9 张截图均摄于 2026-12-24 t17 收尾构建，UOS 截图中状态/关于页显示的版本字样仍为历史 `0.1.0.0~alpha2`；其后代码、构建与包升级为 `0.1.0.0~alpha1-1`、`0.1.0.0~alpha1-2`，当前为 `0.1.0.0~alpha1-3`（`--version` 输出 `0.1.0.0~alpha1`），alpha1-2（Rime 部署/依赖映射）与 alpha1-3（fcitx4 运行状态判定）均不改界面结构，未重拍截图；截图中的版本字样与检查项计数以拍摄时版本为准（见 §15、§16）。主树当前 9 张由 t7（2026-12-24，t5 复核修订）以 `.tmp/t20-build` 最终二进制在 Deepin 25 真桌面（`DISPLAY=:0`、`QT_QPA_PLATFORM='dxcb;xcb'`、`QT_SCALE_FACTOR=0.8`）与隔离 XDG 夹具重拍并逐张目检（**代理目检，非人工验收**）：均只有一条 DTK 标题栏（左侧绿色控制中心/蓝色安装器应用图标、居中标题、菜单键、最小化/最大化/关闭按钮）；t2 初版的 `offscreen` 图已全部替换。UOS 工作树的 9 张由 t3 在 UOS 20 真桌面重拍（同尺寸、不同哈希，见 §13.3 与该工作树 `docs/verification.md` §3.5）：

| 截图 | 尺寸 / 字节 / sha256 前 12 位 | 内容 |
| --- | --- | --- |
| `installer-page0-check.png` | 940×760 / 149395 / `501f6c6655dc` | 环境检查页：单条 DTK 标题栏（蓝色安装器图标、居中标题、菜单键、最小化/最大化/关闭）、17 项（通过 12、提醒 1、阻塞 0、信息 4）、`DListView` 可见行（系统信息/信息、fcitx5/提醒、Rime 用户目录/共享数据/rime_deployer/librime 运行库/Lua 插件/OpenCC 简繁转换/通过）、结论行与 fcitx5 建议、“重新检查/下一步：安装”按钮（方案源文件目录与 `文件数: 21`、Onboard 布局见诊断日志与卸载回滚截图） |
| `installer-page1-options.png` | 940×760 / 95053 / `fdf4b5c1acb7` | 安装页：`DFrame` 安装选项面板、将执行摘要（启用 `xiaobai_simp`、配置 fcitx5 profile、部署、重载、安装 Onboard T9 布局）、路径、`DCommandLinkButton` 高级选项折叠区（默认折叠）与 `DSuggestButton`/`DPushButton` |
| `installer-page2-rollback.png` | 940×760 / 61506 / `b0dcce597dba` | 卸载与回滚页：`DListView` 中已提交事务 `20261222-143930-13abb883`、时间、25 个文件与恢复说明 |
| `installer-page3-diagnostics.png` | 940×760 / 227546 / `2bde71b2eb91` | 诊断日志页：`DTextEdit` 完整检查清单（fcitx5 提示、“方案源文件…`文件数: 21`”、Onboard 虚拟键盘/T9 布局资源目录）、复制诊断信息/打开控制中心按钮 |
| `settings-status.png` | 1000×780 / 129045 / `54a5ce26b32e` | 状态概览：单条 DTK 标题栏（绿色控制中心图标、居中标题、菜单键、最小化/最大化/关闭）、`DMainWindow` 200 px 原生侧栏与选中项、运行环境（Deepin 25 系统/内核、fcitx5 与输入法运行状态未探测（离线模式）、Rime 用户目录、librime/Lua、Onboard 与 T9 布局已安装、方案已启用、版本 Qt 6.8.0/DTK 6.7.52）；离线提示与操作按钮（重新部署 Rime 高亮，其余多数灰态） |
| `settings-t9.png` | 1000×780 / 121759 / `e2395da6b9a5` | T9 设置：受管键说明与离线提示；首屏 7 个 `DSwitchButton`（4 ON / 3 OFF：选词与改词记忆、短语组合、编码提示、emoji 联想为 ON；超四字联想、数字编码提示、颜文字联想为 OFF）蓝 ON/灰 OFF 与“已开启/已关闭”标签；`9 个/页` 为 `DSpinBox`；其余设置在 `QScrollArea` 下方滚动区 |
| `settings-skin.png` | 1000×780 / 116181 / `d9f07e3d8ec7` | 皮肤页：当前绑定 `Theme=deepin-light · DarkTheme=deepin-dark · UseDarkTheme=True`、`DStyledItemDelegate` 主题列表（4 个内置预设，另有系统只读 `deepin-dark`/`deepin-light`/`默认`/`默认深色`）、深浅色配对（跟随系统）灰色开关、应用/副本/导入/导出/重置/删除按钮、离线提示；10 项颜色编辑与 8 组图片组在下方滚动区 |
| `settings-diagnose.png` | 1000×780 / 103491 / `f50c5ea5e3ee` | 诊断与修复（离线 21 项）：错误 1、警告 0、提示 3、正常 17；`DStyledItemDelegate` 按级别着色列表与详情面板，离线禁用修复按钮（含 7 个修复动作） |
| `settings-about.png` | 1000×780 / 139206 / `89b9b2332ca3` | 关于：控制中心范围（五页 + 内置托盘）、部署安装器、不迁移项、安全约束、GPL-3.0-or-later 许可证、短标签“项目官网/上游仓库”与用户数据路径 |

完整 sha256（主树 `docs/images/`，与 `.tmp/t17-verify-deepin/hashes.tsv` 逐项一致）：

```text
501f6c6655dc9f411b0940e621dc3ad01cc086a43292ff883096d5884293f4c1  docs/images/installer-page0-check.png
fdf4b5c1acb785ba31be7021125dbe80d642c00332e25833ca93f22276aab12d  docs/images/installer-page1-options.png
b0dcce597dba7b41b4a63f34bf6c9bfd73691c356e92fffb27378cdbef02ffd0  docs/images/installer-page2-rollback.png
2bde71b2eb91be551fe588bc4546cbee9caf7a13ee0634c978ca089da2f29523  docs/images/installer-page3-diagnostics.png
89b9b2332ca3d9d4c2b2e23a047b0e98bc5376a089f2f63ce6694fefaa484b96  docs/images/settings-about.png
f50c5ea5e3eea0850aee528aa991571683b95b1018600ea35ba90ab958b8dcbe  docs/images/settings-diagnose.png
d9f07e3d8ec716b6acb587d4a8094181a8eec8ed2e6055e0d9097b8653a4d16c  docs/images/settings-skin.png
54a5ce26b32e072a51b1aec504e3f2387950cbe4c9a8661dccf2ef4a40fa34bf  docs/images/settings-status.png
e2395da6b9a5f4327f5ffcd6bcfd891bc29447bef5abe7e52a1481de0bf8a2f3  docs/images/settings-t9.png
```

- 重拍命令（t7）：控制中心经 `.tmp/t17-repair/launch-settings.sh --offline --page <status|t9|skin|diagnose|about> --lang zh_CN`（隔离 HOME/XDG 夹具副本 `.tmp/t17-repair/fixtures/settings-shots`，复制自 `.tmp/t8-shots3/`）；安装器经 `.tmp/t17-repair/launch-installer.sh`（隔离夹具副本 `.tmp/t17-repair/fixtures/installer-doc`，复制自 `.tmp/t8-doc/`，参数 `--scheme-dir <fixture>/scheme --resources-dir linux/resources/onboard`，事务 `20261222-143930-13abb883` 25 项；页签经 `xdotool` 点击切换）；两脚本均在 Deepin 25 真桌面以 `DISPLAY=:0`、`XAUTHORITY=/run/linglong/Xauthority`、`QT_QPA_PLATFORM='dxcb;xcb'`、`QT_SCALE_FACTOR=0.8` 启动 `.tmp/t20-build` 最终二进制，经 `xdotool search --onlyvisible --pid` 定位窗口（设置 1000×780、安装器 940×760，位置 118,22）并由 `.tmp/t17-repair/capture-window.sh`（`xshot` 裁剪 + `pnmtopng`）抓图；只读回放夹具，不写真实 XDG；9 张新图哈希与 t2 旧图、t5 旧图全部不同。
- 安装器夹具 `scheme/` 清单 22 条目（含 `default.custom.yaml` 模板），实际安装负载 21 个 + 合并 `default.custom.yaml` + fcitx5 `profile` + 2 个 Onboard 布局 = 25 个路径；诊断页“方案源文件…`文件数: 21`”。CMake 在构建/安装时把 `share/icons`（含 3 个 SVG）复制到 `<build>/share/icons` 与安装前缀，`app_identity::applicationIcon()` 可解析前缀主题路径并回退 SVG，因此构建树与安装前缀都能取到应用图标；离屏平台下 DTK 标题栏不绘制应用图标与窗口按钮属于 `offscreen` 渲染限制，t7 交付图已改为 DXCB 真桌面重拍，标题栏图标与窗口按钮完整可见（§13.1–§13.2）。
- 截图信息以程序逻辑与夹具为准；离线模式下“输入法运行状态/Onboard 运行状态”显示“未探测（离线模式）”，不代表真实运行状态。UOS 20 的 9 张截图来自真桌面（t3），见 §7、§13.3。

### 3.6 Onboard T9 布局结构测试与隔离加载（t10 定稿）

- 布局结构：`linux/resources/onboard/xiaobai-t9.onboard` 与 `xiaobai-t9.svg` 为 **380×413、32 键**：工具栏 3 键 `settings`/`move`/`hide`（`key-settings` `x=8`、`key-move` `x=131`、`key-hide` `x=254`，各 `118×36`、`y=8`、间距 5）；顶部候选行 9 个 `key-cand-1..9`（`y=49`、`36×48`、`x=8..336`）；原九宫格/方向/确认等 20 个 T9 键保持原几何（`y=102/179/256/333`，高 72），`0` 横跨三列。`move` 使用 Onboard 原生 `id=move` 移动按钮语义。
- Rime `key_binder` 在 `has_menu` 时把普通数字 `1`–`9` 映射为 `KP_1`–`KP_9` 选择候选；librime ≥1.5（Deepin 1.17）无候选时按 `send_sequence "{n}{Return}"` 提交数字，而 librime 1.4.0（UOS 20）不支持 `send_sequence`，受管补丁降级为 `{accept: N, send: N, when: always}`（数字键 handled=1，但不自动附带 Return，建议使用小键盘或 Onboard 九宫格输入 T9 编码；详见 §17.3 与 `docs/rime-audit.md`）。原九宫格 `KP_*` 键不变。
- `t9-onboard` 启动前自动部署（t10）：从已安装资源目录读取随包 `xiaobai-t9.onboard`/`.svg`，原子替换写入当前用户 `$XDG_DATA_HOME/onboard/layouts/`；目标为符号链接或非普通文件时拒绝；只写用户目录，不触碰 `/usr/share/onboard`；资源缺失或写入失败时输出明确告警并回退系统布局继续启动。
- 结构测试 `tst_onboard_layout`（1160 checks，主树与 UOS 均 PASS）：核对 XML 可解析、32 个键与 SVG 几何一一对应且不越界/不重叠、键 id 集合与文件顺序（`settings`/`move`/`hide`、`key-cand-1..9`、原 20 个 T9 键）、数字顺序 `7 8 9 / 4 5 6 / 1 2 3`、`0` 横跨三列、左列标点顺序 `， 。 ？ ！`、方向键十字布局、`settings`/`move`/`hide` 的工具栏属性、候选项 `group=t9-candidate`/keysym `0x31`–`0x39`/标签 `1`–`9`/tooltip 含“候选”，并断言候选行位于工具栏下、所有原 T9 键行之上。
- 包装器测试 `tst_onboard_wrapper`（264 checks，主树与 UOS 均 PASS）：覆盖路径解析、PNG 校验、背景加载、系统 `onboard` 定位、随包布局自动部署（符号链接/异常目标拒绝、资源缺失回退）、绘制辅助、补丁安装与回退 e2e。
- UOS 20 真桌面（t10）：全新 `XDG_DATA_HOME`、未运行安装器时启动 `t9-onboard --layout xiaobai-t9`，日志确认 Onboard 加载用户目录 `xiaobai-t9.onboard`；拖动 `move` 按钮窗口从 `(455,570)` 移至 `(535,620)`；证据 `.tmp/t10-before.png`、`.tmp/t10-after.png`、`.tmp/t10-verified.png` 与 `.tmp/uos-transfer/t10-onboard3.log`。主树与 UOS 工作树 5 个相关文件逐字节一致。
- 边界：未在真实 X11/Wayland 会话人工点击验证所有按键与输入效果，`gsettings` 默认布局持久化未实机验收；`t9-onboard` 背景绘制在 Onboard 窗口内的真实视觉效果未实机验收（§8）。

### 3.7 安装器离屏自检与安装树

- `tst_installer_offscreen`（101 checks 主树 / 108 UOS）：离屏启动安装器窗口，四页 `--screenshot` 校验 PNG 且 IHDR 尺寸为 940×760；`--self-test` 断言“自检通过”“标题栏显示标题内容：通过”“高级选项开关渲染正常（6 项）：通过”；校验初始页签、诊断项与阻塞状态一致性、框架选择、四页签切换与越界拒绝、6 个 `DSwitchButton` 的 objectName/可访问名/默认状态/ON-OFF 抓图差异、隔离安装/卸载（fcitx5 框架、`rimeUserDir`、事务、profile 合并、Onboard 布局、部署/重载日志、sysroot `default.yaml` 不变、卸载恢复）。
- `tst_install_tree`（137 checks）：对统一构建 `cmake --install --prefix <隔离前缀>` 校验 `bin/t9-{installer,settings,onboard}`、`share/t9linux/scheme/`（22 个文件：`manifest.json`、`README.md`、`default.custom.yaml` 模板与 21 个可安装负载）、`share/t9linux/onboard/{xiaobai-t9.onboard,xiaobai-t9.svg}`、`share/t9linux/i18n/` 4 个 `.qm`、`share/icons/hicolor/scalable/apps/` 3 个 SVG 与 `share/applications/` 3 个 `.desktop`（含 `Exec`/`Icon`/`X-Deepin-AppID`、`Name[zh_CN]`/`Name[en_US]` 断言；`keyboard` 的 `Exec=t9-onboard --layout xiaobai-t9 --size 380x413`）；随后在源码树外运行安装后的 `t9-installer --check --json`（`ready=true`、`scheme.fileCount=21`、`framework.selected=fcitx5`、资源目录指向前缀）与 `t9-settings --screenshot`。所有写入在 `T9_TEST_TMP`/临时前缀。
- `tst_package_layout`（162 checks）：核对 `debian/` 元数据（`debian/links` 6 条软链、当前最终版本 `0.1.0.0~alpha1-2`（`:358` 包版本断言；`:356` 运行时断言保持 `0.1.0.0~alpha1`；历史 alpha1-1/alpha2 中间口径保留于 §11、§14）、`debian/copyright` 的 GPL-3+ / GPL-2+ 与 vendor patch 条目、根 `LICENSE`）；在临时前缀模拟 `/opt/apps/<appid>/files` 运行 `linux/scripts/stage-apps-layout.sh`，验证 `entries/applications` 3 个入口绝对 Exec（`/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/t9-{installer,settings}` 与 `t9-onboard --layout xiaobai-t9 --size 380x413`）、`files/share` 副本保持相对 Exec、3 个 SVG/图标名匹配、`files/bin` 三程序存在且可执行、重复执行幂等、缺包装器或 Exec 偏离时失败且不创建 `entries/`。

## 4. 隔离端到端验证（t14/t16/t18 历史记录）

t14/t16/t18 的原始临时目录（`.tmp/repair-e2e`、`.tmp/repair2-*`、`.tmp/t18-*` 等）已清理，以下为历史记录摘要；t8 未重跑真实 `rime_deployer` 的完整安装/卸载链路，当前方案的隔离安装夹具见 §3.5。

- **t14 安装与探针**（`.tmp/repair-e2e`，当时方案 19 个负载）：`--install --yes --json` 退出码 0，事务 `20261221-143122-f35fb00e`，`deployed=true`、`rolledBack=false`、`reloaded=false`（验证时 fcitx5 未运行），`writtenPaths` 23 项（19 个方案负载 + 2 个 Onboard 布局 + 合并后的 `default.custom.yaml` + fcitx5 `profile`）；真实 `rime_deployer --build` 成功，临时 `rime_probe` 在 Rime 进程内调用 `process_key` 传入 X11 keysym `KP_6`/`KP_4`（不经过操作系统输入栈、不注入系统按键）得到 `preedit=[64] cursor=2` 与 7 个候选（你/呢/日/米/兒/迷/擬），验证了方案安装、custom patch 启用、真实部署与 Rime 九宫格处理链路。
- **t14 卸载与恢复**：`--uninstall --yes --transaction … --json` 退出码 0，`restoredPaths` 23 项、`redeployed=true`、`reloaded=false`；用户原有 `default.custom.yaml` 与 `profile` 逐字节恢复，方案与 Onboard 布局移除，`--check --json` 回到方案未启用、无事务；保留的 Rime 运行期产物（`build/`、`*.userdb/`、`user.yaml`）符合设计。
- **t14 失败回滚**：预置无效 `schema_list` 使真实部署器失败，`--install --yes --json` 退出码 1，`ok=false`、`deployed=false`、`rolledBack=true`、`writtenPaths=[]`；用户配置 SHA-256 与回滚前一致，方案/Onboard 文件不存在，事务目录留作审计。
- **t16 无会话总线/无 fcitx5 路径**：`env -u DBUS_SESSION_BUS_ADDRESS` 等隔离下 `--check` 与 `--install` 均不误报 fcitx 运行中，`reloaded=false`；`writtenPaths` 23 项（当时方案 19 个负载）与合并结果一致。
- **t18 独立复审**：给出 `verdict=pass`，在 `.tmp/t18-run` 重跑无总线安装/探针/卸载，在 `.tmp/t18-rollback` 验证失败回滚；宿主 6 路径快照不变，8 张截图哈希未变。
- **与当前树的差异**：当前 `scheme/manifest.json` 为 22 条目、可安装负载 21 个（新增 `xiaobai_kaomoji` 相关负载与 `dicts/ywz.dict.yaml` 等），隔离安装事务因此为 25 个路径；t8 只在 `.tmp/t8-doc` 用假 `rime_deployer` 验证安装事务与截图，未重跑真实部署器完整 E2E。

## 5. 安装树与打包（Debian / `/opt/apps`）

- **当前最终打包（2026-12-26，T3/T4，alpha1-3）**：两树 `debian/changelog` 顶层新增 `0.1.0.0~alpha1-3` 条目（两树哈希一致 `f89b53459fd7bcd24ff6c80b1196f8a43721243131c4bcaa3cc96da1efef1c01`），`tst_package_layout.cpp:358` 包版本断言 alpha1-3、`:356` 运行时断言保持 alpha1；`debian/rules`（`e3199935…c94661`）与 `debian/links`（`b9142b1c…4046`）两树未改。Deepin 25 包 `.tmp/fcitx4-fix/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb` **12,167,928 字节**、SHA-256 `14dec235093ad7b6df0f3f28d17675150208d822d3048a7efdff9034991b26f0`（T4，`changes` `902a4c35…9c96d71`、`buildinfo` `5d332415…1be57b`；Version/Architecture/6 软链/4 QM/3 二进制/Depends 无 UOS-only 依赖泄漏，`verify-deepin.sh` 14 断言通过）；UOS 20 原机包 `.tmp/fcitx4-fix/uos/pkg/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb` **12,100,532 字节**、SHA-256 `f6e0c20674ae4e4c9378ce616642abd7972f6f0ce70657c2c82dfa89bc7f0daf`（T3，原机构建 + 6 条 `/usr/share` 软链校验通过，`verify-uos.sh` 6/6）。`--version` 均输出 `0.1.0.0~alpha1`（预期元数据差异）。详见 §16.4 与 `docs/packaging.md` §5；历史 alpha1-2 两包见下条与 §15。两包均未真实安装/卸载；本机与 UOS 均无 `lintian`。
- **历史 alpha1-2 打包（2026-12-25，T3/T4；已被 alpha1-3 取代）**：Deepin 25 包 12,161,568 B（`f04aa556724923b8b1543f95e68f7d4ee834b357554db09b19f75e469a9b5e4d`）、UOS 20 包 12,100,996 B（`53200a12456d19441506b08c69f9c28401e56786334f59a60ae8813d76b41b97`），详见 §15 与 `.tmp/t0-uos-rime/`。
- **历史 alpha1-1 打包（2026-12-24，T1/T2/T7/T8；已被 alpha1-2 取代）**：两树版本与测试断言曾统一回退为 `0.1.0.0~alpha1-1`（`debian/links` 6 条软链与全部 t17/t11 修复保留）。Deepin 25 包 `.tmp/package-alpha1/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-1_amd64.deb` **12,151,244 字节**、SHA-256 `bfb238baab3f45d5326ebf02eba3744aa36d6a22d19b90eadde6531178b2e657`（T2 `verify.sh` 11 组全过，`Installed-Size 39514`）；UOS 20 包 `.tmp/package-alpha1/uos/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-1_amd64.deb` **12,086,728 字节**、SHA-256 `4bec3dc6b8f3e83756b7cedffd953b4449379b6a39f50b58ccc730eead932375`（T8 本地 255 PASS / 远端 98 PASS，`Installed-Size 39292`）。两包均含 6 条 `/usr/share` 软链、74 个常规文件与 7 条软链、`md5sums` 74/74、`desktop-file-validate` 6/6 退出 0，`--version` 均输出 `0.1.0.0~alpha1`。详见 §14 与 `docs/packaging.md` §5。
- **历史 alpha2 中间包（2026-12-23 t11/t18，已被最终 alpha1 取代）**：UOS 20 工作树在 t11 后重建的 alpha2 `.deb`（`0.1.0.0~alpha2-1`，**12,068,040 字节**，SHA-256 `4728eeb1a7c46271dc18d7d65c081aeb0f4868c0782e7c97f95b671d0594264e`，含随包 Rime Lua 运行库）；主树 alpha2 验收包（t18/alpha2 阶段，**11,155,128 字节**，SHA-256 `356a33a7…83fadeb`，界面重构前）。二者仅作历史记录与旧包对照。UOS 旧规则 alpha1 包（t3 首轮，12,086,816 B，SHA-256 `eecb59e7…6baa93`）已归档于 `.tmp/package-alpha1/uos/t3-old-rules/`，报告 `report-t3-old-rules.md` 标明被最终包取代；T2 attempt2 失败证据保留在 `.tmp/package-alpha1/deepin/logs/attempt2-*`。
- **历史打包记录**：alpha2 包在主树与 UOS 工作树均升级 `0.1.0.0~alpha2-1`，新增 `debian/links` 6 条 `/usr/share` 软链（3 个 `.desktop` → `/usr/share/applications/`、3 个 SVG → `/usr/share/icons/hicolor/scalable/apps/`，目标为 `/opt/apps/<appid>/entries/` 对应文件）；主树 `.deb` 11,155,128 B（`356a33a7…83fadeb`）、UOS 旧 `.deb` 11,096,756 B（`a4a79bfb…8c3f`），解包核验 `md5sums`、6 条软链、6 份 desktop、无 setuid 通过，真实 `dpkg -i` 与启动台显示未实机验收（§11）。更早的 t18 主树 `.deb` 为 11,156,252 B（`60ab9c28…e963f38`，`dpkg-buildpackage -b -us -uc` 退出 0，`md5sums` 68/68、6 份 desktop 经 `desktop-file-validate` 退出 0、`dpkg-checkbuilddeps` 退出 0）；t16 为 11,155,600 B（`c03bc31d…bbe9ecb`，应用根 66 文件/26 目录）；t15 首建 11,155,172 B。完整打包说明与逐项校验见 [`docs/packaging.md`](packaging.md)。
- 三个桌面入口的 `entries/applications` 绝对 `Exec` 为 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/bin/t9-installer`、`…/t9-settings`、`…/t9-onboard --layout xiaobai-t9 --size 380x413`；`files/share/applications` 副本保持相对 `Exec`（`t9-installer`/`t9-settings`/`t9-onboard --layout xiaobai-t9 --size 380x413`）；`Icon` 与 `X-Deepin-AppID` 对齐；`desktop-file-validate` 对 entries 与 files/share 共 6 份 desktop 均退出 0（installer/settings 仅有 `Settings;Utility;` 多主分类提示，keyboard 无提示）；`entries/icons` 与 `files/share/icons` 共 6 个 SVG 及源码 3 个 SVG 均通过 XML 解析；解包目录中 `t9-installer --version` / `t9-settings --version`（offscreen）正常，`t9-onboard` 在隔离 XDG、PATH 前置假 `onboard` 时输出 `FAKE-ONBOARD --layout xiaobai-t9 --size 380x413` 并退出 0（原样透传，无背景回退路径）。
- 打包脚本 `linux/scripts/stage-apps-layout.sh` 先校验后写入：要求 `files/bin` 三个程序存在且可执行，接受 CMake 相对 Exec 或已改写绝对 Exec（幂等），`files/share` 保持相对，缺失或偏离时失败且不创建 `entries/`。随包 Rime Lua 运行库位于 `files/lib/t9linux/rime-lua/`（`linux/vendor/rime-lua/` 经 CMake 安装），deb 的 `debian/install` 仅安装 `entries/*` 与 `files/*`，不写系统库目录。
- 限制：本机与 UOS 均无 `lintian`（未做 lintian 检查）；两树 `.deb` 均未在真实系统安装/卸载（仅解包核验与隔离目录运行 `--version`/`--help`/离屏启动）；UOS 20 仅按 fcitx4 栈验收（未安装/测试/提示 fcitx5）；已知问题 F1 保留，人工验收时确认接受或后续修复（§14）。

## 6. 宿主不变性与只读边界

- 共享 `default.yaml` 只读复核：`/run/host/rootfs/usr/share/rime-data/default.yaml` 的 SHA-256 为 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`，t8/t14/t16/t18/t19/t5/t6/t7 与 t17 收尾各阶段一致；未修改共享 Rime/Onboard 数据（15:16 再次复核一致）。
- 构建、测试、截图与翻译回填的全部写入都位于仓库 `.tmp/`（`.tmp/t5-deepin-build`、`.tmp/t5-shots`、`.tmp/t8-doc`、`.tmp/t8-shots3`、`.tmp/uos-transfer` 等）或 `T9_TEST_TMP`；Chroot 包装器将仓库绑定到 `/mnt`，`HOME`/`XDG_*`/`TMPDIR` 全部指向 `.tmp/`，`T9_SYSROOT` 只读映射宿主 rootfs。UOS 侧写入仅在其用户目录 `~/t9-uos` 与远端工作抄本。
- 真实用户目录与宿主 `/usr/share` 未被本次验证写入；`.deb` 构建在 `.tmp/` 或 `~/t9-uos` 内完成；未执行 `pkexec`/`--install-deps`，未切换 NumLock/CapsLock，未启动真实 Onboard/输入法守护进程（主树截图与测试为 offscreen 与夹具进程；UOS 真桌面仅运行 `t9-settings`/`t9-installer`/`t9-onboard` 做页面与布局拖动核验）。t10 的 `t9-onboard` 布局自动部署只写当前用户 `$XDG_DATA_HOME/onboard/layouts/`；t11 的 Lua 运行库只写用户 `$XDG_CONFIG_HOME/fcitx/lib` 与 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json`，未触碰系统 `/usr/share/onboard`、`/usr/share/fcitx`、`/usr/lib` 或 `/usr/share/rime-data`。
- t14/t18 的 6 路径宿主快照（含用户真实 XDG 与 `/run/host/rootfs/usr/share/{rime-data,onboard}`）在历史记录中安装前后排序 diff 为空；t5/t6/t7 复核了 `default.yaml` 哈希、仓库状态与两树 `docs/images` 哈希。

## 7. UOS 20 最终同步复验（t6 历史记录；t17 新记录见 §13.3）

> 以下为 t6（2026-12-23）历史记录；t17 收尾（t3，2026-12-24）在最终构建上的 UOS 20 真桌面标题栏/页面复验、新 9 张截图与已知问题 F1 见 §13.3，当前计数以 §3.1、§13 为准。

UOS 20（`uos@172.16.83.128`，`ID=uos`、`VERSION_ID=20`、`VERSION_CODENAME=eagle`，GCC 8.3.0、glibc 2.28、Qt 5.11.3、DTK 5.6.16，fcitx4 栈：fcitx 4.2.9 + fcitx-rime 0.3.2、librime 1.4.0、librime-data 0.38、libopencc2-data 1.0.5、policykit-1、onboard 1.4.1.23-1，`librime-data-stroke` 有候选未安装，仓库无 fcitx5-rime、librime-plugin-lua/octagram、rime-prelude/rime-essay）在独立工作树 `.tmp/uos-v20`（分支 `master-uos-v20`，HEAD `116efc5`，未提交）完成 DTK 原生界面重构移植、最终构建、CTest、翻译同步与真桌面页面核验（t6，2026-12-23）；主树工作树只含本文件与文档/翻译改动，未改 UOS 工作树代码。

- **同步范围与保留功能**：t6 将主树 DTK 重构（t2/t3/t4 及 t14/t15/t16）移植到 `.tmp/uos-v20`，并按 Qt 5 / DTK 5 与 fcitx4 语义适配（Qt 5.11/Threads/lrelease 兼容、fcitx4 查询不传 `-n`、UOS 缺失包映射限定为 fcitx4 栈真实包名、`isUosEnvironment` 相关文案）；保留五页控制中心、`SkinPage`/`SkinStore`、`TrayIcon`、`OnboardBackground`、`t9-onboard` 包装器与 t10 布局自动部署、t11 随包 Rime Lua 运行库、三桌面入口/图标、32 键/380×413 Onboard 布局；未恢复旧 `pages.{h,cpp}`。UOS 工作树该分支的每页文案已清理旧“未验证/仅代码级”表述；`T9CheckBox` 同主树删除。
- **UOS 最终构建与测试**：在远端 `~/t9-uos/t6-build-clean` 以 `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS=ON T9_BUILD_INSTALLER=ON T9_BUILD_TESTS=ON T9_BUILD_TRANSLATIONS=ON T9_INSTALL=ON`（Qt 5.11.3 / DTK 5.6.16、`/usr/lib/qt5/bin/{lrelease,lupdate}`、Ninja）配置/构建（日志 `.tmp/uos-transfer/t6-clean.sh`、`t6-clean-configure.log`、`t6-clean-build.log`），configure/build 退出 0、**123/123 目标**；CTest **27 项全部通过、7014 checks（历史）**（C++ 26 项 6750 + 包装器 264），17.95 s，`-V` 18.32 s、0 failed；逐项日志 `.tmp/uos-transfer/t6-clean-ctest-verbose.log`。UOS 平台差异计数（`tst_environment` 109、`tst_dependency_installer` 63、`tst_settings_core` 328、`tst_installer_core` 379、`tst_installer_offscreen` 108）见 §3.1；`tst_onboard_layout` 1160、`tst_onboard_wrapper` 264、`tst_package_layout` 162、`tst_rime_runtime` 84 全部通过。
- **真桌面页面核验（t6）**：在 UOS 20 真桌面分别运行最终构建的 `t9-settings` 与 `t9-installer`，逐页核对五页控制中心（状态、T9、皮肤、诊断、关于）与安装器四页向导（环境检查、安装、卸载与回滚、诊断日志）以及高级选项展开态：`DMainWindow` 侧栏与 `DTitlebar` 居中标题正常，T9 页 8 个 `DSwitchButton`、皮肤页 2 个 `DSwitchButton`、安装器高级选项 6 个 `DSwitchButton` 的 ON/OFF 状态与标签清晰；`DListView`/`DDrawer`/`DTextEdit`/`DCommandLinkButton`/`DWarningButton` 渲染正常；9 张 `docs/images` 截图已由真桌面重拍（尺寸同主树：安装器 4 张 940×760、控制中心 5 张 1000×780，哈希与主树不同；该批 t6 图已由 t17 t3 新图取代，见 §13.3）。1.25× 缩放核验通过；深色主题未验证（DTK 5.6.16 的 `themeType` 恒为 Light，无法切换）；1.5× 未测（屏幕 1610×915）。源树直跑时安装器标题栏不显示应用图标、安装页 `DComboBox` 使用绿色回退箭头（t6 时环境限制；t17 后生产前缀/安装后标题栏图标正常，见 §13.1、§13.3）。
- **运行期修复与根因**：`settings_store.cpp` 的 `kMapping` 已为 26 字符（t17 补 `static_assert` 与回归）；此前“UOS Qt5 将不完整 UTF-8 解码写入 NUL”的描述已更正为 t17 的根因（原 25 字符映射使 `'z'` 取到结尾 NUL，主树 Deepin 25/Qt 6.8.0 同样复现）；fcitx4 运行状态与当前输入法查询不使用 `-n`/D-Bus，UOS 安装器与诊断仅提示 fcitx4 栈缺失项。
- **Onboard 自动部署与真桌面拖动（t10）**：全新 `XDG_DATA_HOME` 未运行安装器时启动 `t9-onboard --layout xiaobai-t9`，Onboard 日志确认加载用户目录 `xiaobai-t9.onboard`；拖动 `move` 按钮窗口从 `(455,570)` 移至 `(535,620)`；主树与 UOS 工作树 5 个相关文件逐字节一致（§3.6）。
- **随包 Rime Lua 运行库实机（t11）**：UOS 20 编译的 `librime` 1.4.0 + `librime-lua` d284336 + Lua 5.3.6 + `fcitx-rime` 0.3.2 纳入 `linux/vendor/rime-lua` 与 CMake/deb 打包，运行期仅部署到用户 `$XDG_CONFIG_HOME/fcitx/lib` 与标记 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json`；UOS 实机 probe9 验证 emoji、编码提示、选词记忆与短语组合全部通过（无 Lua error）。t11 后 `t9-installer --check` 为 17 项（通过 9、提醒 4、阻塞 0、信息 4）；t6 源树直跑时的阻塞项（未随包 Lua 运行库、系统缺 `librime-plugin-lua`）随之消除。UOS `.deb` 重建为 12,068,040 B（SHA-256 `4728eeb1a7c46271dc18d7d65c081aeb0f4868c0782e7c97f95b671d0594264e`），包内哈希与 manifest 一致。
- **翻译与文档（t7）**：UOS 工作树 4 份 `.ts` 为 installer 409 条 ×2、settings 721 条 ×2，0 unfinished / 0 obsolete / 0 空翻译；`lrelease` 重建 4 个 `.qm`（`.tmp/t7-verify/uos-qm/`）；`tst_i18n` 105 checks 通过；README 与 `docs/` 保留 fcitx4 专有内容并同步 DTK 原生控件、32 键布局、7 个修复动作、随包 Lua 运行库与 GPL-3.0-or-later 许可证说明。
- **许可证与包内容**：`debian/copyright`、`LICENSE`、SPDX 文件头与主树一致（GPL-3.0-or-later，两树各 109 处）；deb 的 `files/lib/t9linux/rime-lua/` 含 manifest 与随包二进制。
- **边界**：UOS 上未执行真实 `.deb` 安装/卸载；未修改共享 `/usr/share/rime-data`、`/usr/share/onboard` 等文件；未拦截/监听/合成键盘事件；真实 fcitx4 桌面输入/切换、真实 Onboard 弹窗背景绘制、真实桌面托盘宿主与皮肤重载未实机验收；`master-uos-v20` 与 `wip` 均保持开放，未执行 `git commit`/`push`/`merge`。

## 8. 未验证项与限制

- **真实桌面交互**：主树构建/测试在 Deepin 25 宿主的 chroot 中执行，t2 与 t7（2026-12-24 重拍复核）在 Deepin 25 真桌面（X11）对最终构建实测标题栏/菜单/侧栏/安装器四页与高级选项，但仍未在运行中的真实 fcitx5 桌面实测 `fcitx5-remote -r` 重载、输入框选词、`fcitx5-remote -s rime` 切换与状态判定（仅单元测试/隔离假命令覆盖；安装/卸载按设计跳过重载）；UOS 20 原机 172.16.83.128（t3，alpha1-3）除真桌面标题栏（DXCB 单标题栏）、页面、布局加载拖动与 `t9-installer --check --json` 只读检查外，已完成真实 DDE 拉起 `/usr/bin/fcitx -d 2`、真实 `/usr/bin/fcitx-remote` status 1/exit 0、`fcitx-remote -r` exit 0 与 status0 夹具复现工单现场（§16.3），但未做真实桌面人工键入/切换。t11 的 emoji/编码提示/选词记忆/短语组合在 UOS 通过 Rime 探针验证，不等同于桌面端到端人工输入验收。
- **Onboard 与软键盘**：真实 X11/Wayland 会话中的 Onboard 弹窗渲染、按键点击、`gsettings` 默认布局持久化未实机验收（隔离 XDG 下 `gsettings set` 退出 0，但随后读取未观察到持久化）；`t9-onboard` 背景绘制依赖系统 Onboard 的 Python 模块（`OnboardGtk`/`LayoutView`）与 `python3-gi`、`gdk-pixbuf`、`cairo`，真实 Onboard 版本兼容性与背景视觉效果未实机验收；依赖缺失时向 stderr 警告并回退系统 `onboard`。`t9-onboard` 只是软键盘启动器，不是常驻第三程序。t10 已在 UOS 真桌面验证用户布局加载与 `move` 拖动。
- **皮肤**：真实 fcitx5 `ReloadAddonConfig("classicui")` 重载生效与主题在真实桌面的渲染未实机验收；离线预览为内存近似绘制；`DColorDialog` 模态点击路径未自动化测试；fcitx4 下皮肤写入禁用（Onboard 背景不受影响）；不提供 Weasel `weasel.yaml` 键名、自绘候选窗、候选网格/动画、托盘位图自定义。
- **托盘**：SNI/DBusMenu 已在私有 `dbus-daemon` 夹具与 `tst_tray` 中验证；真实桌面托盘宿主（StatusNotifierHost/Watcher）的接管、图标显示与点击交互未实机验收；无宿主/无总线静默降级。
- **界面渲染与可访问性**：主树截图为 Deepin 25 真桌面（DXCB）+ 隔离夹具生成，代理目检，非人工验收；CMake 已把 `share/icons`（含 3 个 SVG）复制到 `<build>/share/icons` 与安装前缀，`app_identity::applicationIcon()` 经主题查找→SVG 回退可解析图标，真桌面截图与安装后/生产前缀均正常显示（t2/t3/t7 真桌面均仅一条 DTK 标题栏并显示图标，§13）；离屏自检中 DTK 标题栏不绘制应用图标与窗口按钮属 `offscreen` 平台渲染限制，不作为交付截图；`DComboBox` 在无主题环境下显示绿色回退箭头；UOS 深色主题因 DTK 5.6.16 `themeType` 恒为 Light 未验证，高对比度与 1.5× 缩放未测（1.25× 已通过）；T9/皮肤页面截图底部内容超出首屏，但页面位于 `QScrollArea` 内可滚动（非缺陷）；可访问名/描述已补齐但未用真实屏幕阅读器验收；`DSwitchButton` 的 ON/OFF 与“已开启/已关闭”标签在离屏与两树真桌面均可见。
- **历史已知问题 F1（本轮 F-C08 已消除）**：UOS 20 DTK5 下 `DPalette::TextLively` 曾在浅色背景近白，导致 `t9-installer` 环境检查页状态列“通过”与结论行可读性极低（`linux/installer/src/installer_window.cpp:128,859`，详见 `.tmp/t17-verify-uos/report.md` §4；历史 UOS 截图 `installer-page0-check.png` `725995071a8a…` 仅作对比基线）。本轮两树 7 处状态文字改用 `TextTitle`，UOS 实机对比度 5.57–19.77:1，重拍图见 §17.5。
- **安装器/打包**：最终 alpha1-3 两包（Deepin 25 12,167,928 B、UOS 20 12,100,532 B）均只做了包结构/元数据/解包与隔离运行时校验，未在真实系统安装/卸载，无 GUI 人工验收；本机与 UOS 宿主均无 `lintian`；`--install-deps`/`pkexec` 未执行，仅命令构造与单元测试覆盖；真实系统 `gsettings`/Onboard 默认布局持久化未验证；`tst_installer_core` 的 root 权限断言需非 DAC 覆盖运行（`setpriv`），直接以 chroot uid 0 运行会失败 2/322（环境限制）；历史 alpha1-2 包（Deepin 25 12,161,568 B、UOS 20 12,100,996 B）、alpha1-1 包（Deepin 25 12,151,244 B、UOS 20 12,086,728 B）、alpha2 包（主树 11,155,128 B、UOS 12,068,040 B）与 UOS t3 旧规则包已被最终 alpha1-3 包取代（§5、§14–§16、`docs/packaging.md` §5）。
- **历史 E2E 与当前方案**：真实 `rime_deployer` 完整安装/卸载/失败回滚/无总线 E2E 来自 t14/t16/t18（当时 19 个方案负载、23 路径），当前 21 个负载/25 路径未在主树重跑真实部署器 E2E；UOS t11 的 probe9 覆盖了随包 Lua 运行库下的 Rime 能力；`scheme/` 的已知编码告警（`Encode failure × 11 条`，如 `3D龙` 等词条）未逐条审计，未修改上游数据。
- **工具链与计数**：主树 Deepin 25（Qt 6.8.0/DTK 6.7.52/glibc 2.38）本轮最终字节构建 28/28（7220 checks，§17）；UOS 20 原机 172.16.83.128（Qt 5.11.3/DTK 5.6.x/glibc 2.28/fcitx4）本轮 Ninja 干净构建 28/28（7329 checks，§17）；alpha1-3 历史基线为 7054 / 7215 checks；历史 alpha1-2 的 7028 / 7189（§15）、t17 收尾的 6885 / 7056（§13）与 t5/t6 的 27 项（6843 / 7014）、t8/t16/历史 t17/t19 的 26 项（6257/6335/6506）见 §10、§12、§13；测试计数差异以各树日志为准（wrapper 为 Python 264 checks）。chroot 内 CTest 需 `setpriv --bounding-set=-dac_override` 降 DAC；`TRANSLATIONS=OFF` 时 `tst_i18n.cpp:172` 与 `tst_install_tree.cpp:336-357` 两项既有失败，最终打包/验收用 `TRANSLATIONS=ON`（28/28）；t12 修复两树 `linux/settings/tests/tst_control_center_e2e.cpp:180-184` `#else` 分支缺 `const QString translationsDir;` 的既有编译缺陷（修复后两树 sha256 `b53e35da…`）。
- **测试稳定性**：本轮 `tst_control_center_e2e` 在 offscreen 下偶发 15 s 单实例探针超时（见 §17.7）；`tst_onboard_wrapper` 曾在 t8 并行全量运行中出现 1 次偶发失败（重跑与后续全量均通过），根因未复现；不影响功能结论，但真实 CI 建议保留重跑或串行执行该测试。
- **翻译**：新增/修改翻译由代理按上下文补齐并通过 XML 0 unfinished/0 obsolete/0 空翻译检查（本轮 t5 见 §17.4），未经母语审校；UOS 真桌面未切换英文界面验收；CLI/stderr 内部诊断为中文非翻译字符串（队长 i18n 裁决）。
- **未执行 git 操作**：本次界面重构、t11/t12 与 t7 文档/翻译改动仍在工作树中（主树分支 `wip/t9-linux-polish-20261222-1717`，UOS 工作树 `master-uos-v20` 位于 `.tmp/uos-v20`），均未 commit/push/merge。

## 9. 证据文件

- **最终 alpha1-3 fcitx4 修复、验证、打包与文档证据（当前，2026-12-26）**：实现 `.tmp/fcitx4-fix/impl/report.md`（含 `verify-main.log`、`ctest-verbose.log`）；UOS 原机 172.16.83.128 构建、CTest、真机 fcitx4 复核与打包 `.tmp/fcitx4-fix/uos/report.md`（含 `verify-uos.sh`、`status0-probe.log`、`status0-check.json`、`deb.sha256`、`pkg/`）；Deepin 25 构建、CTest 与打包 `.tmp/fcitx4-fix/deepin/report.md`（含 `verify-deepin.sh`、`logs/`、`cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb` 与 `.changes`/`.buildinfo`）；文档与翻译同步 `.tmp/fcitx4-fix/docs/report.md`（含 `check-docs.sh`、`logs/`）。
- **历史 alpha1-2 打包与文档证据（2026-12-25；已被 alpha1-3 取代）**：T3 UOS 真机与打包 `.tmp/t0-uos-rime/uos/report.md`（含 `logs/`、deb 本地副本 `.tmp/t0-uos-rime/artifacts/uos/`）；T4 Deepin 打包 `.tmp/t0-uos-rime/deepin/report.md`（含 `logs/`、deb `.tmp/t0-uos-rime/artifacts/deepin/`）；T1 实现 `.tmp/t0-uos-rime/impl/report.md` 与 `t9-report.md`/`t11-report.md`/`t12-report.md`；T10 版本元数据 `.tmp/t0-uos-rime/release/report.md`；T5 文档与翻译 `.tmp/t0-uos-rime/docs/report.md` 与 `logs/`。
- **历史 alpha1-1 打包、复审与文档证据（2026-12-24；已被 alpha1-2 取代）**：T1 `.tmp/package-alpha1/version/report.md`（sha256 `21e76f88eb380ce20d9442d01ca0a629894d483b04af010c7df029e978afef11`）及日志 `t1-main-ctest*.log`、`t1-uos-ctest*.log`、`t1-*-version-probe.log`；T2 `.tmp/package-alpha1/deepin/report.md`（sha256 `6ea15933d44b6cdd29e00aab8b794ee4113c99850b1cb63d2cb092f9d3d2fcb1`）、包与 `verify.sh`/`logs/`；T8 `.tmp/package-alpha1/uos/report.md`（sha256 `d645dc19bc66bf0e4d44009a18bf5271bd5ad298a7f7b48fb739f338ccc4627f`）、包与 `logs/`、`remote-verify*.log`、历史 T3 归档 `report-t3-old-rules.md`/`t3-old-rules/`；T7 `.tmp/package-alpha1/rules-fix/report.md`；T6 `.tmp/final-verify/report.md` 与 `logs/independent-checks.log`（`SUMMARY: 289 PASS / 0 FAIL / 289 total`）；t12 复审 `.tmp/t17-review/report.md`（verdict=pass）；T4 `.tmp/package-alpha1/docs/report.md`、`verify_docs.py`、`logs/`、`qm-main/`、`qm-uos/`、`ts-main-lupdate/`、`ts-uos-lupdate/`。
- 构建与测试（当前 t17 收尾）：主树 `.tmp/t20-build/`（Qt 6.8.0、DTK 6.7.52、`T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON`）、`.tmp/t17-finalize/logs/{configure-main,build-main,ctest-main}.log`（28/28、11.64 s）、`.tmp/t17-docs/logs/ctest-main-verbose.log`（28/28、6885 checks、11.86 s）；UOS 20 远端 `~/t9-uos/t20-build/`、`.tmp/t17-finalize/logs/{configure-uos,build-uos,ctest-uos}.log`（28/28、13.58 s）、`.tmp/t17-docs/logs/ctest-uos-verbose.log`（28/28、7056 checks、14.04 s）；逐项计数 `.tmp/t17-docs/logs/checks-totals.txt`。历史构建与测试 `.tmp/t5-deepin-build/`（t5：27 项、6843 checks）、`.tmp/uos-transfer/t6-clean-*`（t6：27 项、7014 checks）、`.tmp/t8-build/`、`.tmp/t16-build/`、`.tmp/t17-build/` 及对应日志。
- 翻译（alpha1-3 t5 复核，当前）：`linux/translations/*.ts`（settings 709 ×2、installer 396 ×2；0 unfinished/obsolete/vanished/空翻译）；UOS `linux/translations/*.ts`（settings 721 ×2、installer 411 ×2；同 0）；日志 `.tmp/t17-docs/logs/{lupdate-*,lrelease-*,ts-state-check.txt}`、主树 `.qm` 副本 `.tmp/t17-docs/qm-main/`（哈希与 `.tmp/t20-build/translations/` 一致）、旧 `.ts` 副本 `.tmp/t17-docs/ts-main-before/`；历史 t7 证据 `.tmp/fill_ts.py`、`.tmp/t7-verify/uos-qm/`、`.tmp/t5-deepin-build/translations/`。
- 截图（t17 收尾）：主树 `docs/images/` 9 张（§3.5 表；t7 于 2026-12-24 以 `.tmp/t20-build` 最终二进制在 Deepin 25 真桌面（DXCB、`QT_SCALE_FACTOR=0.8`）重拍并目检，脚本/夹具副本/日志/旧图备份在 `.tmp/t17-repair/`；哈希表 `.tmp/t17-verify-deepin/hashes.tsv`，真桌面证据 `.tmp/t17-verify-deepin/desktop/` 35 文件与 `logs/`，报告 `.tmp/t17-verify-deepin/report.md`）；只读夹具副本 `.tmp/t17-repair/fixtures/settings-shots/`（复制自 `.tmp/t8-shots3/`）与 `.tmp/t17-repair/fixtures/installer-doc/`（复制自 `.tmp/t8-doc/`，含 `scheme/` 与 `state/t9linux/transactions/20261222-143930-13abb883/`）、抓图脚本 `.tmp/t17-repair/{launch-settings.sh,launch-installer.sh,capture-window.sh,xdo.sh}`；UOS 20 `docs/images/` 9 张（t3 真桌面重拍，F1 保留未改，哈希表 `.tmp/t17-verify-uos/hashes.tsv`、证据 `desktop/`、`logs/`、报告 `.tmp/t17-verify-uos/report.md`，远端 `~/t9-uos/t17-verify-uos/` 同步）；历史 `.tmp/t5-shots/final-docs/`。
- 打包（当前与历史）：最终 alpha1 两包 `.tmp/package-alpha1/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-1_amd64.deb`（12,151,244 B，SHA-256 `bfb238baab3f45d5326ebf02eba3744aa36d6a22d19b90eadde6531178b2e657`）与 `.tmp/package-alpha1/uos/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-1_amd64.deb`（12,086,728 B，SHA-256 `4bec3dc6b8f3e83756b7cedffd953b4449379b6a39f50b58ccc730eead932375`），及各包 `report.md`/`verify.sh`/`logs/`，见首条；历史 alpha2 包 UOS `~/t9-uos/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha2-1_amd64.deb`（12,068,040 B，sha256 `4728eeb1a7c46271dc18d7d65c081aeb0f4868c0782e7c97f95b671d0594264e`）、`.tmp/uos-transfer/final-manifest-check.log`、主树 `.tmp/acceptance/alpha2-deepin/`（11,155,128 B，sha256 `356a33a7…83fadeb`）仅作历史对照；更早 `.tmp/t15-deb/`、`.tmp/t16-deb/`、`.tmp/t18-deb/`、`.tmp/t6-deb-final2/`、`.tmp/t12-deb/`。
- Onboard 布局：`linux/resources/onboard/xiaobai-t9.{onboard,svg}`；结构/包装器测试 `.tmp/t5-deepin-build`（`tst_onboard_layout` 1160、`tst_onboard_wrapper` 264）；t10 真桌面证据 `.tmp/t10-before.png`、`.tmp/t10-after.png`、`.tmp/t10-verified.png`、`.tmp/uos-transfer/t10-onboard3.log`；背景测试 `tst_onboard_background` 153。
- 随包 Rime Lua（t11）：`linux/vendor/rime-lua/`（manifest、README、补丁、预构建库与构建脚本）、`.tmp/uos-transfer/t11-librime-build1.log`、`.tmp/uos-transfer/final-manifest-check.log`、`t9-uos-final-20261223-0015.tar.gz` 与其 `.sha256` / `.files.sha256`；UOS 实机 probe9 日志随 t11 记录。
- UOS 20 历史（t6）：`.tmp/uos-v20/`（工作树，不提交）、远端 `~/t9-uos/t6-build-clean`、本地日志 `.tmp/uos-transfer/t6-clean.sh`、`t6-clean-configure.log`、`t6-clean-build.log`、`t6-clean-ctest-verbose.log`、`.tmp/t6-clean-ctest.log`、`.tmp/t6-clean-ctest-verbose-summary.txt`；历史真桌面截图 `.tmp/uos-*.png`。当前 t17 证据见上两条。
- 许可证（t12）：根 `LICENSE`（SHA-256 `3972dc97…b36986`）、`docs/licensing.md`、`.tmp/t7-spdx-main.txt`（SPDX 计数 109/109）；`debian/copyright` 与测试见 `tst_package_layout` 162。
- 安全扫描：命令与结果见 §3.4（当前 24 处命中行均在 `docs/`/`README.md`，`linux/`、`scheme/` 零命中）。
- 宿主只读复核：`/run/host/rootfs/usr/share/rime-data/default.yaml` SHA-256 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`。
- 历史证据（t8/t16/历史 t17/t19/alpha2）保留于 `.tmp/t8-*`、`.tmp/t16-*`、`.tmp/t17-build*`、`.tmp/t17-verify-*`、`.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz*`、`.tmp/acceptance/`，详见 §10、§11；t17 收尾文档/翻译证据见 `.tmp/t17-docs/`。

## 10. t16 最终集成复验与 UOS 20 最终同步记录（历史）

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
3. **保留主树新功能（不得回退）**：`SettingsWindow` 原生外壳与 `main.cpp` 页面注册（status/t9/skin/diagnose/about）、`T9SettingsPage`、`SkinPage`/`SkinStore`、`TrayIcon`、`OnboardBackground`、`t9-onboard` 包装器与三桌面入口/图标、`xiaobai-t9` 31 键/380x413 布局（t13；t10 后为 32 键、工具栏新增 `move` 并等宽三键）、Onboard 背景区（t14）、`OnboardAdapter` 包装器优先启动与 `stage-apps-layout.sh` 三入口/CMake 安装规则（t15）。旧 `pages.{h,cpp}` 已删除，UOS 侧旧 `tst_settings_core` 断言按主树新契约调整，不恢复旧页。
4. **翻译合并**：以主树 4 份 `.ts` 为基（`t9-settings` 654 条 ×2、`t9-installer` 384 条 ×2，0 unfinished），合入 UOS 新增条目（t9 工作树的 installer 399 条与 settings 664 条快照 `.tmp/uos-transfer/main-settings-ts-updated/`），在 UOS 上重新执行 `lupdate`/`lrelease`，确保中英均 0 unfinished/obsolete/空翻译后再运行 `tst_i18n`。
5. **UOS 20 复验**（`T9_QT_MAJOR=5`、`T9_DTK_MAJOR=5`、`T9_BUILD_SETTINGS=ON`、`lrelease`/`lupdate` 指向 `/usr/lib/qt5/bin/*`）：全量配置与构建；全量 CTest（应覆盖主树 26 项，含 `tst_install_tree`、控制中心 8 项、`tst_onboard_wrapper`、`tst_onboard_layout` 1107、`tst_skin_*`、`tst_package_layout`；`t9-onboard` 的背景路径依赖 `python3-gi` 与 Onboard 模块，缺失时记录回退测试结果）；真实只读 `--check` 复核 `active/selected=fcitx4`、`selectionValid=true`、缺失仅 `librime-data-stroke`；t13 候选行/尺寸、t14 背景、t15 包装器/三入口、t8 控制中心在 UOS 隔离/离屏下复验；UOS 不构建 `.deb`、不执行真实安装/卸载。
6. **约束**：只写当前用户 XDG 与用户 Rime 目录；不修改 `/usr/share/rime-data`、`/usr/share/onboard` 等共享文件；不拦截、监听或合成键盘事件；UOS 远端临时文件放其工作目录，主树临时文件只放 `.tmp/`；未获用户验收前不执行 `git commit`/`push`/`merge`。
7. **遗留项（历史计划；其中 UOS 工作树最终同步与复验已在 t19 完成，见 §10.4，不再列为遗留）**：真实桌面交互（fcitx5 重载/选词、Onboard 窗口背景渲染与 `gsettings` 持久化、真实 SNI 托盘宿主、皮肤重载渲染）、真实系统 `.deb` 安装与 `lintian`、真实 `rime_deployer` 完整 E2E（当前 21 负载/25 路径未重跑），以及 UOS 上 `librime-plugin-lua` 缺失时的 Blocking 提示（手动安装，不提供虚构包名）。

### 10.3 历史 t17 修复记录（设置 algebra 的 26 字母映射；编号早于本轮，与本轮标题栏 t17 无关，见 §13）

> 说明：本节“t17”是 2026-12-23 前的历史编号（设置 algebra 映射修复），本轮 2026-12-24 的 t17 标题栏收尾见 §13；两者不是同一批工作。

t10 独立审查发现 `linux/settings/src/settings_store.cpp` 的 `kMapping` 只有 25 个字符（`"8889994445556661111222333"`），而 `digitForLetter()` 以 `letter - 'a'` 为下标取映射，`'z'` 取到字符串结尾 NUL，导致 `algebraLines()` 生成 `xform/^z/<NUL>/` 与 `xform/z/<NUL>/` 并写入用户 `xiaobai_simp.custom.yaml`。t17 在主树 `wip/t9-linux-polish-20261222-1717`（未提交）修复：

- **修复**：`kMapping` 改为 26 字符 `"88899944455566611112223333"`（p,q,r,s→1、t,u,v→2、w,x,y,z→3，`'z'`→`'3'`），并加 `static_assert(sizeof(kMapping) - 1 == 26)` 防止再次漏字符。
- **回归测试**：`linux/settings/tests/tst_settings_core.cpp` 新增 78 项检查（196→274）：26 字母逐项覆盖两条 xform（含 `xform/^z/3/`、`xform/z/3/`）、默认 52 条与 Filter 54 条 xform、全部规则无 NUL；`save` 后 `xiaobai_simp.custom.yaml` 含 52 条 xform、无 NUL/U+FFFD，保留用户注释与 `custom_phrase/dict_file` 等其他键；重新 `load()` 无警告且设置等于默认。
- **验证**：全新构建目录 `.tmp/t17-build`（配置 `.tmp/t17-configure.log`、编译 `.tmp/t17-build.log`，仅 2 条既有 `tst_transaction` 告警）；`tst_settings_core` PASS 274 checks；全量 CTest 26/26、6335 checks（`.tmp/t17-ctest.log` 13.49 s、`.tmp/t17-ctest-verbose.log` 13.32 s；C++ 25 项 6231 + `tst_onboard_wrapper` 104）。未改变 `.ts`（无新增界面文案），未改动 UOS 工作树，未执行 git 写操作。
- **根因更正**：该缺陷与 UOS、Qt5 或 UTF-8 解码无关——主树 Deepin 25（Qt 6.8.0）同样复现，任何平台都会因下标越界取到 NUL。UOS 工作树此前文档中“UOS Qt5 将不完整 UTF-8 解码写入 NUL”的成因描述是错误的，t19 同步时按本节更正。
- **分支基线**：主工作树 `wip/t9-linux-polish-20261222-1717` 是 t16 集成基线并含 t17 修复（t18 打包依赖备选修正见 `debian/control` 与 `docs/packaging.md`）；UOS 20 最终同步与复验记录写在 `master-uos-v20` 工作树（`.tmp/uos-v20`）的 `docs/verification.md`（由 t19 执行并回传主树），两处计数以各自构建日志为准。

### 10.4 t19 终验记录（F2：UOS 20 最终同步、构建、CTest、翻译与归档）

t19 在 `.tmp/uos-v20`（分支 `master-uos-v20`，HEAD `116efc5`，未提交）完成 F2；主树工作树仅修改本文件，未改代码/测试/翻译/资源，也未移植 t9 的 25 个 UOS 工作树改动（§10.2 为 t16 准备的历史计划）。最终工作树相对主树工作区差异为 45 个文件（35 个代码/翻译/构建与新增测试 + 10 个文档）。

- **最终同步**：在 t9 集成的 `master-uos-v20` 工作树上合入 t17 F1 与 t18 F3（`settings_store.cpp` 26 字符映射 + `static_assert`、`tst_settings_core` t17 78 项回归并保留 UOS 2 个专用测试块、`debian/control` 9 项 Recommends 备选、`tst_package_layout` 151 checks），并同步 UOS 相关文档；未恢复旧 `pages.{h,cpp}`，未改动 t8/t13/t14/t15 新功能。UOS 工作树当时 C++ 计数：`tst_environment` 109、`tst_dependency_installer` 63、`tst_installer_core` 379、`tst_installer_offscreen` 91、`tst_install_tree` 123、`tst_settings_core` 326、`tst_package_layout` 151、`tst_i18n` 105（均为 t19 历史计数）。
- **最终构建**：`.tmp/uos-v20` 快照传至远端 `~/t9-uos/src-final`，在全新 `~/t9-uos/build-final` 以 `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS=ON T9_BUILD_TESTS=ON` 配置/构建（lrelease/lupdate 指向 `/usr/lib/qt5/bin/*`）；配置退出 0、构建 **119/119 步退出 0**，仅 2 条既有 `tst_transaction.cpp` 编译告警；本地日志 `.tmp/uos-transfer/configure-final.log`、`build-final.log`。
- **全量 CTest**：**26/26 通过、6506 checks**（C++ 25 项 6402 + Python `tst_onboard_wrapper` 104），`ctest -V -j1` 耗时 37.61 s，0 failed、无 `DBG` 输出；含 `tst_install_tree`、控制中心 8 项、`tst_onboard_wrapper`、`tst_onboard_layout` 1107、`tst_onboard_background`、`tst_skin_store`、`tst_skin_page`、`tst_tray`、`tst_control_center_e2e`、`tst_package_layout`、`tst_i18n`；UOS 上 `python3-gi` 与 Onboard 模块可用，Onboard 包装器回退分支由既有夹具覆盖。日志 `.tmp/uos-transfer/ctest-final-verbose.log`。
- **翻译**：在 UOS 上执行 `cmake --build build-final --target t9-update-translations`，4 份 `.ts` 均 0 新增（installer 399 ×2、settings 666 ×2）；随后用 `/usr/lib/qt5/bin/lrelease` 重建 4 份 `.qm`；解析 XML 确认 0 unfinished、0 obsolete、0 空翻译；执行前后 SHA-256 一致（`.tmp/uos-transfer/ts-final-before.sha`、`ts-final-after.sha`，与 §7 的 4 个哈希一致）；`tst_i18n` 105 checks 通过。
- **真实只读 `--check`**：隔离 `HOME`/`XDG_*` 到 `~/t9-uos/realcheck-final`，保留 DBUS，离屏执行，退出 0；`framework.active=fcitx4`、`requested=auto`、`selected=fcitx4`、`selectionValid=true`；`missingPackages=[librime-data-stroke]`、`ready=false`；诊断计数 blocking 1 / warning 4 / pass 8 / info 4；本次会话 fcitx4 守护进程未运行，故“输入法框架（Fcitx 4）”为提醒项；fcitx4 当前输入法按设计跳过且未调用 `-n`；rime-lua 为手动安装阻塞项，输出无 `fcitx5-rime`/`librime-plugin-lua` 引导。证据 `.tmp/uos-transfer/realcheck-final.json`、`realcheck-final.log`。
- **最终归档与一致性**：归档 `.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz`（15,434,191 字节，230 条 tar 记录/180 个文件，排除 `.git`/`.tmp`/`.agent-teams`，SHA-256 `ae2860f83a5ec7deb09079e329737cfb62cc384a3619af1f2c006af08d65602a`，见同名 `.sha256`）；文件级清单 `.tmp/uos-transfer/t9-uos-final-20261223-0015.tar.gz.files.sha256` 对 180 个文件逐一与工作树及归档解包核对一致（`FILES_IDENTICAL`、`MANIFEST_VERIFIED`）。
- **旧归档处置**：旧 `.tmp/uos-transfer/t9-uos-final.tar.gz`（历史临时归档，已清理；SHA-256 `079fff38db3e8d72c0ed7d06eba5fefbde2ddefdccfecd96a9bce21b30ce9dae`，2026-12-22 23:17）与最终工作树存在 19 个文件的中间态差异（settings `main.cpp`/`settings_store.cpp`、skin/settings 测试、2 份安装器 `.ts`、8 份文档、两份 README），已改名为 `t9-uos-intermediate-20261222-2317.superseded.tar.gz`，并写 `t9-uos-intermediate-20261222-2317.SUPERSEDED.md` 说明其不得作为最终证据。
- **约束与边界**：`wip/t9-linux-polish-20261222-1717` 与 `master-uos-v20` 均保持开放，无 commit/push/merge；主树仅新增本文件改动；UOS 未构建 `.deb`、未执行真实安装/卸载；未修改共享 `/usr/share/rime-data` 等文件；未拦截、监听或合成键盘事件；仅写隔离 XDG/用户 Rime。真实桌面输入切换、真实 Onboard 窗口/背景渲染与 `gsettings` 持久化、真实 SNI 宿主、皮肤重载渲染、真实 `.deb` 安装与 `lintian`、完整 Rime 部署 E2E 仍未实机验收。

## 11. alpha2 启动台入口修复与双平台验收包重打（历史）

用户验收反馈在 Deepin 25 宿主与 UOS 20 测试机安装 alpha1 后启动台不显示三个 desktop 图标。alpha1 只把桌面入口与图标装在 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/entries/{applications,icons}/`，而 Deepin 25/UOS 20 启动台从 `/usr/share/applications/` 与 `/usr/share/icons/hicolor/scalable/apps/` 等标准 XDG 目录枚举应用；同机其他应用均在这些目录有入口或软链。

- **修复**：主树与 `.tmp/uos-v20`（`master-uos-v20`，未提交）新增 `debian/links`，由 `dh_link` 安装 6 条符号链接：3 个 `.desktop` → `/usr/share/applications/`，3 个 SVG → `/usr/share/icons/hicolor/scalable/apps/`，目标均为 `/opt/apps/<appid>/entries/` 下对应文件；版本同步升级为 Debian `0.1.0.0~alpha2-1`（CMake 数值基 `0.1.0.0`、运行时版本 `0.1.0.0~alpha2`、`debian/changelog` 追加 alpha2 条目并保留 alpha1），`debian/control` 描述补充软链说明；`tst_package_layout` 增加 links/alpha2 断言，`tst_settings_ui`、`tst_control_center_e2e` 版本串同步更新；主树与 UOS 的 `README.md`、`docs/packaging.md` 同步更新。未执行 git 写操作。
- **主线构建与测试**：`.tmp/alpha2-main-build` 配置/构建退出 0，CTest **26/26、6342 checks**（`tst_package_layout` 158 checks）。**UOS 20 构建与测试**：在 `~/t9-uos/alpha2-build` 以 `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS=ON T9_BUILD_TESTS=ON`（Qt 5.11.3 / DTK 5.6.16 / `/usr/lib/qt5/bin/lrelease`）配置/构建退出 0，CTest **26/26、6513 checks**（24.63 s；`tst_package_layout` 158、`tst_onboard_layout` 1107、`tst_onboard_wrapper` 104 等全部通过）；UOS 日志 `.tmp/acceptance/uos-alpha2-logs/alpha2-{configure,build,ctest,deb-build}.log`。
- **Deepin 25 验收包**：`.tmp/acceptance/alpha2-deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha2-1_amd64.deb`，11,155,128 字节，SHA-256 `356a33a71a40db387af363fa9129544bdc13d58ada45ad2bae484bc2823fadeb`，已复制 `/home/yxzl/Desktop/`（0644）。解包核验：Version `0.1.0.0~alpha2-1`，Qt 6 / DTK 6 Depends；`md5sums` 全部 OK；6 条 `/usr/share` 软链指向 `/opt/apps/<appid>/entries/` 对应文件；无 setuid；6 份 desktop 经 `desktop-file-validate` 退出 0（installer/settings 仅 `Settings;Utility;` 提示）；证据 `.tmp/acceptance/alpha2-verify-deepin.log`。
- **UOS 20 验收包**：`~/t9-uos/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha2-1_amd64.deb`（本地副本 `.tmp/acceptance/alpha2-uos/`），11,096,756 字节，SHA-256 `a4a79bfbf1ce6520770d2550b38f24245d5b339ae85a4e0b112247a86bcf8c3f`，已复制 `/home/uos/Desktop/`（0644）。解包核验：Qt 5 / DTK 5 Depends；`md5sums` 68/68 OK（UOS 中文 locale 输出“成功”）；6 条软链、无 setuid、6 份 desktop 校验通过；版本输出 `t9-installer 0.1.0.0~alpha2（Qt 5 / DTK 5 (5.6.16)）` 与 `t9-settings 0.1.0.0~alpha2`；证据 `.tmp/acceptance/alpha2-verify-uos.log`。
- **边界与遗留**：仅完成包内解包验证，尚未在真实系统执行 `dpkg -i` 安装/卸载、启动台缓存刷新或重启后的图标显示实机验收；alpha1 包仍保留在两台桌面；`wip/t9-linux-polish-20261222-1717` 与 `master-uos-v20` 均未 commit/push/merge。

## 12. DTK 原生界面重构与双分支最终验证（t2/t3/t4、t10–t12、t14–t16、t5/t6/t7；历史记录，当前结论见 §13）

### 12.1 界面重构范围与行为保持

> 本节为界面重构期历史记录；其中标题栏描述（t2/t14 的无条件 `DTitlebar::setEmbedMode(false)` 等）已被 t17 的 §13.1 统一策略取代，当前行为与计数以 §3、§13 为准。

- **设置外壳与页面（t2）**：主窗口改 `DMainWindow` 原生侧栏（200 px），t2 时以 `DTitlebar::setEmbedMode(false)` 修复离屏空白标题栏（t17 起改为仅 DXCB/offscreen/minimal 退出嵌入，菜单键可见、图标前缀解析，见 §13.1）；状态/诊断/关于页裸 `QPushButton` 改 `DPushButton`/`DCommandLinkButton`；诊断列表显式挂 `DStyledItemDelegate` 并按级别着色；关于页链接改短标签“项目官网/上游仓库”，URL 放入可访问描述与提示；T9 页删除自绘 `T9CheckBox`（`t9_check_box.h` 已删除并同步 CMake 翻译源），改用 `DCheckBox`/`DRadioButton`/`DSpinBox`/`DFrame`/`DLabel`，随后 t15 将开关统一替换为 `DSwitchButton` + `DLabel` 标题与可见“已开启/已关闭”状态标签；`fuzzGroup_` 双布局修复。objectName、信号槽、设置写入与离线禁用逻辑保持不变。
- **皮肤页（t3/t16）**：主题列表显式 `DStyledItemDelegate`，高度随主题数在 3–8 行自适应；新增 10 项 fcitx5 classicui 安全颜色键（`InputPanel/NormalColor`、`InputPanel/HighlightColor`、`InputPanel/HighlightBackgroundColor`、`InputPanel/HighlightCandidateColor`、`InputPanel/Background/Color`、`InputPanel/Highlight/Color`、`Menu/NormalColor`、`Menu/HighlightCandidateColor`、`Menu/Background/Color`、`Menu/Highlight/Color`），每项 `DLineEdit` 十六进制输入 + `DPushButton` 色块（`DColorDialog`，支持 alpha）+ 重置按钮；非法输入报错且不写草稿/禁用保存；`#rrggbb`/`#rrggbbaa` 规范化；实时离线预览含预编辑“ni hao”高亮；图片组颜色键与 `draft_.recipes.roles[i].fill` 同步；`QFileDialog` 换 `DFileDialog`；只读/离线沿用 `canEditNow()`/`canWrite`；主题/图片组控件可访问名补齐。t16 将 `pairCheck_`、`saveApplyCheck_` 换为 `DSwitchButton` + `DLabel`，objectName（`skinPairCheck`/`skinSaveApplyCheck`）、默认值与保存/应用/配对行为不变。
- **安装器（t4/t14）**：四页向导改 `DMainWindow` + `DTabBar`；环境检查/事务表 `QTreeWidget` → `DListView` + `DStandardItem` + `DStyledItemDelegate`（主副标题 `DViewItemAction`、右侧状态/文件数、状态色走 `DPalette` 角色）；诊断日志 `QPlainTextEdit` → `DTextEdit`（保留等宽字体）；安装选项包 `DFrame`；高级选项标题改 `DCommandLinkButton`（修复原 `DDrawer` 标题无点击切换），6 项步骤改 `DSwitchButton` + `DLabel`（objectName 与原默认值不变）；按钮改 `DPushButton`/`DSuggestButton`/`DWarningButton`；空事务状态居中 `DLabel`；安装页放入 `QScrollArea`，高级抽屉展开后 940×760 可滚动；窗口 `resize(940,760)`；t14 补 `DTitlebar::setEmbedMode(false)` 修复空白标题栏并新增自检断言“标题栏显示标题内容”“高级选项开关渲染正常（6 项）”（t17 起标题栏统一由 `window_chrome` 配置，见 §13.1；自检断言保留）。
- **验证与测试同步**：`tst_settings_ui` 475、`tst_t9_settings_page` 464、`tst_skin_page` 664、`tst_installer_offscreen` 101（主树）随重构更新；T9 页像素差值断言改为控件属性与渲染检查；离屏截图测试锁定 940×760；新增皮肤 10 项颜色键、非法输入拦截、预编辑预览、图片组 fill 同步等回归。`--screenshot` 之外另有 `DApplication` 样式探针与 UOS 真桌面核验（t5/t6），补充 t1 审计指出的“仅可渲染”证据不足。

### 12.2 主树 Deepin 25 终验（t5，2026-12-23）

- 干净配置 `.tmp/t5-deepin-build`（Qt 6.8.0 / DTK 6.7.52、GCC 12.3.0、RelWithDebInfo、`T9_BUILD_SETTINGS=ON`、`T9_BUILD_TESTS=ON`、Qt6 lupdate/lrelease）退出 0（历史 t5）；完整构建 `.tmp/t5-deepin-build.log` 有 4 条既有告警（`tst_transaction.cpp:192/:200`、`mainwindow.cpp:60/:275`），最终增量构建 `.tmp/t5-deepin-build-final2.log` 0 条 warning，`t9-settings`/`t9-installer` 与全部 27 个测试目标 Built。
- 全量 CTest：`.tmp/t5-deepin-ctest-final.log` **27 项全部通过（历史）、14.55 s**；逐项 6843 checks（`.tmp/t7-main-ctest-verbose.log`、15.60 s）。`tst_installer_core` 在 root 下 2/302 权限断言失败的环境限制仍成立，`setpriv --bounding-set=-dac_override` 下 302 全过。当前计数见 §3.1、§13.2。
- 样式与渲染：`.tmp/t5-probe-dappstyle` 在 `Dtk::Widget::DApplication` 下输出 `style=chameleon`；9 张 docs/images 截图由 t5 用当时最终代码重生成（t17 起已由 t2 新图取代，见 §3.5、§13.2），逐张目检：设置五页 DTitlebar 居中标题、200 px 侧栏与蓝色选中项、T9/皮肤 `DSwitchButton` 蓝 ON/灰 OFF 与标签、离线禁用灰度、诊断彩色级别行与详情、关于短标签；安装器四页居中标题、页签、`DListView` 行、`DTextEdit` 日志、`DWarningButton`/`DCommandLinkButton`；page0 17 项（通过 12、提醒 1、阻塞 0、信息 4），page2 事务 `20261222-143930-13abb883`（25 文件），page3 日志含“方案源文件…文件数: 21”。
- 边界：主树为 chroot + `offscreen` 验证与截图，代理目检；真实桌面交互与安装/卸载未执行（§8）。

### 12.3 UOS 20 终验（t6，2026-12-23）

- `.tmp/uos-v20`（`master-uos-v20`，未提交）合并主树 DTK 重构与 t10/t11/t12；Qt 5.11.3 / DTK 5.6.16 干净构建 **123/123 目标**（历史 t6）；CTest **27 项全部通过（历史）、7014 checks**（17.95 s / `-V` 18.32 s），平台差异计数见 §3.1 与 §7。当前计数见 §13.3。
- 真桌面逐页核验（详见 §7，历史 t6）：五页控制中心 + 安装器四页与高级选项展开；t6 的 9 张真桌面图已由 t17 t3 新图取代（哈希见 §3.5、§13.3）；1.25× 通过；深色因 `themeType` 恒 Light 未验证；1.5× 未测；源树直跑无应用图标/`DComboBox` 绿色回退箭头为当时环境限制。
- Qt5/DTK5 编译确认：`DMainWindow`、`DStyledItemDelegate`、`DListView`/`DStandardItem`、`DViewItemAction`、`DTextEdit`、`DFrame`、`DDrawer`、`DCommandLinkButton`、`DSuggestButton`/`DWarningButton`、`DSwitchButton`、`DRadioButton`、`DSpinBox`、`DLineEdit`、`DColorDialog`、`DFileDialog` 均在 UOS 构建通过；`DCheckBox` 已不再用于 T9/皮肤/安装器开关（`.ts` 中 `T9CheckBox` 仅作翻译上下文保留）。

### 12.4 t10 / t11 / t12

- **t10（Onboard 布局）**：32 键 + `move` 按钮；`t9-onboard` 启动前自动部署到 `$XDG_DATA_HOME/onboard/layouts/`（原子替换、拒绝符号链接、只写用户目录、失败告警回退）；主树与 UOS 工作树 5 个文件逐字节一致；`tst_onboard_layout` 1160、`tst_onboard_wrapper` 264；UOS 真桌面加载用户布局并拖动 `move`（`(455,570)`→`(535,620)`）；未修改 `/usr/share/onboard`。
- **t11（随包 Rime Lua 运行库）**：`linux/vendor/rime-lua/`（librime 1.4.0 + librime-lua d284336 + Lua 5.3.6 + fcitx-rime 0.3.2）纳入 CMake/deb 打包；运行期仅部署到用户 `$XDG_CONFIG_HOME/fcitx/lib` 与 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json`；`tst_rime_runtime` 84；UOS 实机 probe9 通过 emoji/编码提示/选词记忆/短语组合（无 Lua error）；`--check` 17 项（通过 9、提醒 4、阻塞 0、信息 4）；UOS `.deb` 重建 12,068,040 B 且包内哈希与 manifest 一致。
- **t12（许可证）**：冲突审计后将全仓统一为 `GPL-3.0-or-later`，根 `LICENSE` 为官方 GPLv3（SHA-256 `3972dc97…b36986`）；主树与 UOS 各 109 个 SPDX 文件头一致；`debian/copyright`、README、关于页/翻译/测试、`docs/licensing.md` 与 vendor 补丁许可同步；主树 4 项关键测试、UOS 3 项测试通过。

### 12.5 t7 翻译与文档（历史）

- 翻译（历史 t7）：主树 settings 709 ×2、installer 394 ×2；UOS settings 721 ×2、installer 409 ×2；8 份 `.ts` 均 0 unfinished / 0 obsolete / 0 空翻译；两树 `lrelease` 各生成 4 个 `.qm`（主树 `.tmp/t5-deepin-build/translations/`、UOS `.tmp/t7-verify/uos-qm/`）；t17 复核无新增文案，见 §3.3、§13.4。
- 文档：双分支 `README.md`、`docs/control-center.md`、`docs/installer.md`、`docs/verification.md`、`docs/core-library.md`、`docs/tool-mapping.md`、`docs/packaging.md`、`docs/licensing.md`、`docs/rime-audit.md` 已同步 DTK 原生控件、颜色/诊断/32 键/随包 Lua/许可证/最终验证数据；UOS 分支保留 fcitx4 专有内容；`docs/images` 文件名与引用一致；禁用旧称谓 0 命中；`linux/`、`scheme/` 安全扫描 0 命中（全仓 24 处均位于文档约束说明）。

## 13. t17 标题栏收尾与双分支真桌面最终验证（2026-12-24；标题栏结论仍有效，计数与版本已被 §15 取代）

本节标题栏/窗口策略结论仍为当前实现依据；§10–§12 与本节的计数（6885/7056 checks）与版本口径（alpha1-1）为历史记录，当前实现与计数以 §15 及 §3 为准。t17 收尾由 t1（双树同步与构建/CTest）、t2（Deepin 25 真桌面与主树 9 张截图初版）、t3（UOS 20 真桌面与 UOS 9 张截图）、t4（双树文档/翻译/哈希同步）、t7（t5 复核后的文档修正、真桌面重拍与哈希更新）完成，未执行 git 写操作。

### 13.1 根因、统一窗口策略与图标解析

- **双标题栏根因**：设置 `t9-settings` 与安装器 `t9-installer` 主窗口使用 `DMainWindow`。DTK 6（Deepin 25）默认经 DXCB 平台插件由 `DTitlebar` 接管窗口装饰；DTK 5（UOS 20，Qt 5.11）在普通 `xcb` 下 `DTitlebar` 默认嵌入，由窗口管理器绘制系统标题栏。t2/t14 曾无条件调用 `DTitlebar::setEmbedMode(false)`，在非 DXCB 的普通 `xcb` 下把嵌入标题栏展开为独立的 `DTitlebar` 并叠加在 WM/GTK 标题栏上，形成双标题栏。该旧行为依赖无条件调用，最终修复后仅在 DXCB/offscreen/minimal 调用 `setEmbedMode(false)`，普通 `xcb` 保留嵌入回退，因此最终构建无法在 Deepin 25 上重放该叠加，也不以修复后截图充当修复前证据。
- **平台判定与 DXCB 加载**：`linux/include/t9linux/window_platform.h` / `linux/src/window_platform.cpp` 提供纯函数 `dxcbPluginAllowedForPlatform()`（`QT_QPA_PLATFORM` 为空或主平台为 `xcb` 时允许，取分号列表首个非空平台）、`dxcbPluginAllowed()` 与 `platformUsesNativeTitlebar(isDxcbPlatform, platformName)`（DXCB 或 `offscreen`/`minimal` 返回 true）；`linux/include/t9linux/window_chrome.h` 的 `window_chrome::loadDxcbIfEligible()` 仅在 DTK5（`DTK_VERSION < 6`）且允许时调用 `DApplication::loadDXcbPlugin()`，DTK6 直接返回 false 不调用。设置与安装器在构造 `DApplication` 前调用该函数：UOS 20 因此走 DXCB 单标题栏，Deepin 25 保持默认 DXCB；显式 `offscreen`/`minimal`/`wayland` 不加载插件。
- **标题栏统一配置**：`window_chrome::configureTitlebar(window, title, icon)` 设置标题、图标、`setMenuVisible(true)` 与 `setSwitchThemeMenuVisible(false)`（菜单键可见：关于本机/退出；主题子菜单隐藏以免与皮肤页重复），并仅在 `platformUsesNativeTitlebar()` 为真时调用 `setEmbedMode(false)`；普通 `xcb` 保持默认嵌入，由 WM 标题栏负责窗口装饰，不再叠加 `DTitlebar`。设置主窗口与安装器四页统一使用该入口（原 t2/t14 的局部 `setEmbedMode(false)` 已移除）。
- **图标解析（前缀优先 + SVG 回退）**：`linux/include/t9linux/app_identity.h` / `linux/src/app_identity.cpp` 提供 `iconThemeSearchPathsForPrefix()`、`ensurePrefixIconThemePath()`（把 `<appDir>/../share/icons` 加入 `QIcon::themeSearchPaths()`）、`applicationIconFilePath()` 与 `applicationIcon()`：先 `QIcon::fromTheme(<iconName>)`，失败则回退 `<appDir>/../share/icons/hicolor/scalable/apps/<iconName>.svg`；图标名沿用 `cn.org.huansoft.xiaobai-t9-ime.settings` / `.installer`（`.keyboard` 供桌面入口）。CMake 构建/安装规则会把 `share/icons`（含 3 个 SVG）复制到 `<build>/share/icons` 与安装前缀，因此 `appDir` 为 `<build>/{settings,installer}` 时前缀为 `<build>/share/icons`，构建树与生产前缀运行均可解析并显示图标；离屏平台下 DTK 标题栏不绘制应用图标与窗口按钮属于 `offscreen` 渲染限制，不作为交付截图（§13.2）。
- **回归测试**：新增 `linux/tests/tst_window_platform.cpp`（42 checks）覆盖 DXCB 插件允许矩阵（空/主平台 `xcb`/显式 `offscreen`/`minimal`/`wayland`/`dxcb`）、`platformUsesNativeTitlebar`（DXCB/offscreen/minimal）与 `app_identity` 前缀主题路径、SVG 路径/回退解析；两树逐字节一致，全量 CTest 通过。`tst_installer_offscreen` 的自检继续断言“标题栏显示标题内容：通过”“高级选项开关渲染正常（6 项）：通过”；既有 `tst_settings_ui`/`tst_control_center_e2e` 在 28/28 中通过。

### 13.2 主树 Deepin 25 最终验证（t1/t2/t4/t7）

- **构建与测试（t1/t4）**：`.tmp/t20-build` 以 Qt 6.8.0 / DTK 6.7.52、`RelWithDebInfo`、`T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON`、Qt6 lupdate/lrelease 重新配置/构建，退出 0（4 条既有告警，§2）；全量 CTest 28/28、6885 checks（t1 11.64 s；t4 `-V` 11.86 s；t2 12.01 s）；新增 `tst_window_platform` 42。
- **真桌面实测（t2/t7）**：Deepin 25 宿主 X11 桌面（`DISPLAY=:0`，1920×1080，1.25× 缩放）以 `.tmp/t20-build` 最终二进制运行 `t9-settings` / `t9-installer`，夹具 `.tmp/t8-shots3`（控制中心）与 `.tmp/t8-doc`（安装器）；t2 窗口几何设置 1250×975 @ (118,22)、安装器 1175×950（t7 以 `QT_SCALE_FACTOR=0.8` 重拍时为 1000×780 / 940×760 @ (118,22)）。实测：`QT_QPA_PLATFORM='dxcb;xcb'` 下两窗口均仅一条 DTK 标题栏，左侧应用图标（设置绿色/安装器蓝色）、居中标题、菜单键打开后含“关于本机/退出”且无“切换主题”子菜单、最小化/最大化/关闭按钮正常；普通 `xcb` 作为回退保留默认嵌入模式：由 WM 标题栏负责窗口装饰，DTitlebar 不再展开为第二条完整标题栏（旧版无条件 `setEmbedMode(false)` 才会叠加；该旧行为无法在最终构建上重放，见 §13.1）；设置原生侧栏 5 项（状态/T9/皮肤/诊断/关于）逐页切换与侧栏显隐正常、T9 页首屏可见 7 个 `DSwitchButton`（4 ON / 3 OFF，`9 个/页` 为 `DSpinBox`，其余在下方滚动区）、皮肤 2 个、诊断 21 项（t7 终图/隔离夹具：错误 1/警告 0/提示 3/正常 17；t2 首次交互旧夹具：错误 1/警告 1/提示 3/正常 16）；安装器四页逐页可见、page0 17 项（通过 12、提醒 1、阻塞 0、信息 4）、page1 高级选项展开后 6 个 `DSwitchButton`（5 ON / 1 OFF）可见、page2 事务 `20261222-143930-13abb883`（25 文件）、page3 诊断日志完整；`t9-installer --self-test` 退出 0 并含“标题栏显示标题内容：通过”“高级选项开关渲染正常（6 项）：通过”；全量 CTest 28/28（12.01 s）。
- **主树 9 张截图（t2 初版 offscreen → t7 真桌面重拍）**：t7 以 `.tmp/t20-build` 最终二进制（含 t5 R5 注释后重建）在 Deepin 25 真桌面以 `QT_QPA_PLATFORM='dxcb;xcb'`、`QT_SCALE_FACTOR=0.8`、隔离 XDG 夹具副本（`.tmp/t17-repair/fixtures/settings-shots` 与 `installer-doc`）重拍 5×1000×780 + 4×940×760，覆盖 `docs/images/`；逐张目检（单条 `DTitlebar`、左侧绿色/蓝色应用图标、居中标题、菜单键、最小化/最大化/关闭 + 设置侧栏/开关/标签/诊断着色/安装器页签/行/日志/高级选项默认折叠）；9 张哈希全部不同于 t2 初版，更新于 §3.5 表、`hashes.tsv` 与本轮 `.tmp/t17-verify-deepin/report.md`；启动台/文件管理器图标由 desktop 入口与 `<build>/share/icons` 解析。
- **边界**：主树构建与 CTest 在 chroot 中执行；真桌面只做窗口/菜单/侧栏/页签/开关观察与操作，未执行真实输入法切换、按键选词或安装/卸载；t4/t7 未改行为源码/debian；t7 为 R5 修订两树 `linux/include/t9linux/window_chrome.h` 注释（R5 菜单键说明，无逻辑变化，两树字节一致，sha256 `6b86e0cb493b53b763f078b381c1ac3e0ecf879e6b19dc842cd58dbeb967be3d`）并重建，同步 UOS 头文件/文档/README 到远端，更新两树文档/README、主树截图与报告/哈希，未改 `.ts`/`debian/`。

### 13.3 UOS 20 最终验证与已知问题（t1/t3/t4）

- **构建与测试（t1/t3/t4）**：远端 `~/t9-uos/t20-build` 以 `T9_QT_MAJOR=5 T9_DTK_MAJOR=5 T9_BUILD_SETTINGS/INSTALLER/TESTS/TRANSLATIONS=ON`、`/usr/lib/qt5/bin/{lupdate,lrelease}` 干净配置/构建：127/127 步退出 0（告警：`tst_transaction.cpp:192/:200` 2 条、`mainwindow.cpp:60/:275` 2 条、DTK5 `loadDXcbPlugin` 弃用 12 条）；全量 CTest 28/28、7056 checks（t1 13.58 s；t4 `-V` 14.04 s；t3 13.41 s）。UOS 平台差异计数与环境（fcitx4、Qt 5.11.3 / DTK 5.6.16）见 §3.1、§7。
- **真桌面实测（t3）**：UOS 20 真桌面（X11 `DISPLAY=:0`、1610×915 @96 DPI、`kwin_x11`、fcitx4；`QT_QPA_PLATFORM=xcb`，`libdxcb.so` 已加载）用生产前缀最终构建（bwrap 挂载 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/files` 到 `~/t9-uos/t20-stage`，隔离 HOME/XDG）运行：`xprop` 显示 DXCB extents `1,1,1,1`、无 `_GTK_FRAME_EXTENTS`，`xwininfo` 仅一帧，即仅一条 DTK 标题栏；设置绿色图标 / 安装器蓝色图标、居中标题、菜单键（关于/退出，无主题子菜单）、最小化/最大化/关闭均正常；无 GTK/WM 双标题栏或空白标题栏。设置原生侧栏 5 项逐页切换、收起/展开正常（T9 页首屏 7 个 `DSwitchButton`：选词与改词记忆、短语组合、编码提示、emoji 联想为 ON，超四字联想、数字编码提示、颜文字联想为 OFF；`9 个/页` 为 `DSpinBox`；其余设置在下方滚动区）；安装器四页逐页、page0 17 项（通过 10、提醒 3、阻塞 0、信息 4，环境差异）、高级选项展开 6 个 `DSwitchButton`（5 ON / 1 OFF）、page2 空事务提示正常；`--self-test` 在“生产前缀 offscreen”“stage offscreen”“stage xcb”三种模式均退出 0，含标题栏与 6 开关自检。
- **UOS 9 张截图（t3）**：真桌面抓取 1610×915 根窗口后按窗口几何裁剪为 5×1000×780 + 4×940×760，覆盖 `.tmp/uos-v20/docs/images`；9 张哈希全部不同于 t6 旧图，逐项与 t3 `hashes.tsv` 一致（UOS 工作树 `docs/verification.md` §3.5）。方法：生产前缀 bwrap + 隔离 XDG（`launch-settings-prod.sh` / `launch-installer-prod.sh`），`QT_QPA_PLATFORM=xcb`；`xdotool` 切页/运行期展开高级选项（交付安装页截图为高级选项默认折叠态），截图前鼠标移出窗口；原始抓取与规范副本在 `.tmp/t17-verify-uos/desktop/`（远端 `~/t9-uos/t17-verify-uos/` 同步）。
- **历史已知问题 F1（非 t17 回归；已由本轮 F-C08 消除，见 §17.5）**：UOS 20 DTK5 下 `DPalette::TextLively` 在浅色背景近白，`t9-installer` 环境检查页状态列“通过”与结论行可读性极低（主树 Deepin 25 正常）。来源：`linux/installer/src/installer_window.cpp:128`（状态色 `DPalette::TextLively`）与 `:859`（结论行），详见 `.tmp/t17-verify-uos/report.md` §4。该缺陷非 t17 引入；本轮保留 UOS 新截图及哈希（含 `installer-page0-check.png` `725995071a8a…`），不隐藏、不替换；建议后续轮次修复后复测并重拍。主树 Deepin 25 同页显示正常。

### 13.4 翻译与文档同步（t4）

- 两树按当时最终代码执行 `lupdate`/`lrelease`（历史记录；本轮见 §17.4）：主树 `/usr/lib/qt6/bin/{lupdate,lrelease}`（chroot），UOS 远端 `/usr/lib/qt5/bin/{lupdate,lrelease}`；日志 `.tmp/t17-docs/logs/`。活动条目主树 709/394、UOS 721/409，8 份 `.ts` 均 0 unfinished / 0 obsolete / 0 vanished / 0 空翻译；无新增/删除文案；两树 `t9-settings_en_US.ts` 均仅引号实体规范化（语义不变，其余 3 份未变；UOS 保留 fcitx4/Qt5 专有文案）。`lrelease` 两树各生成 4 个 `.qm`，哈希与 t1 `t20-build/translations/` 一致；`tst_i18n` 105 checks 在两树 28/28 中通过。
- 文档：主树与 UOS 工作树同步更新 `docs/verification.md`（当前结论 §1/§3/§7/§8/§9/§13，历史 §10–§12）、`README.md`、`docs/control-center.md`、`docs/installer.md`、`docs/core-library.md`、`docs/tool-mapping.md`、`docs/packaging.md`、`docs/licensing.md`、`docs/rime-audit.md`、`docs/skin-audit.md`；UOS 保留 fcitx4 专有内容与 Qt5 构建差异。旧 27 项计数仅在历史小节保留（不再使用旧通过率写法）；旧标题栏陈述（无条件 `setEmbedMode(false)`、菜单键隐藏、缺图标）逐处改为 §13.1 口径。证据、命令与 diff 摘要写 `.tmp/t17-docs/report.md`。
- 边界：t4 仅修改 `docs/`、`README.md`、`linux/translations/`（仅实体规范化）及 UOS 对应文件与 `.tmp/` 证据，未改源码/截图/debian，未执行 git 写操作；真桌面验证不包含真实输入法输入与切换（§8）。

## 14. 历史 alpha1-1 版本回退、打包验收与复审（2026-12-24，t1–t12；已被 §15 取代）

本节记录当时的交付口径：版本从中间 `0.1.0.0~alpha2-1` 统一回退为 `0.1.0.0~alpha1-1`，alpha2 与 alpha1-1 均仅作为历史记录保留（当前最终为 `0.1.0.0~alpha1-2`，见 §15）。所有工作树改动均未提交（无 git 写）。

### 14.1 版本回退与构建（T1）

- 两树（主树 `wip/t9-linux-polish-20261222-1717`、UOS 工作树 `.tmp/uos-v20` / `master-uos-v20`）将 `debian/changelog`、CMake/运行时版本、`tst_package_layout`、`tst_settings_ui`、`tst_control_center_e2e` 等版本断言与 README/docs 统一回退到 `0.1.0.0~alpha1-1`；`debian/links` 6 条软链与 t17 标题栏、t11 R8 等全部修复保留。
- 主树 `.tmp/t20-build` 构建与 CTest **28/28、6885 checks**；UOS 20 `~/t9-uos/t20-build`（fcitx4-only；`T9_QT_MAJOR=5 T9_DTK_MAJOR=5`）CTest **28/28、7056 checks**；记录见 `.tmp/package-alpha1/version/report.md`。主树 `git status --porcelain` 142→143 项（新增 M `debian/changelog`，属 inScope）；UOS 工作树 143 项；两树均无新增未跟踪文件。

### 14.2 历史 alpha1-1 包（T2/T7/T8；已被 alpha1-2 取代）

- 打包规则 T7：两树 `debian/rules` 均加入 `override_dh_shlibdeps: dh_shlibdeps -Xlib/t9linux/rime-lua` 与 `override_dh_strip: dh_strip --no-automatic-dbgsym -Xlib/t9linux/rime-lua`（sha256 `e3199935241187430712df95ed159061b7a8d0103da2dac197791f4d12c94661`），避免随包 Rime Lua 运行库把 UOS 侧 boost/glog/leveldb 等库名带入 Depends；T7 报告记录排除规则与 T1 报告哈希口径更正（`report-md-correction-diff.txt`）。
- **Deepin 25（Qt6/DTK6，T2）**：`.tmp/package-alpha1/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-1_amd64.deb`，**12,151,244 B**，SHA-256 `bfb238baab3f45d5326ebf02eba3744aa36d6a22d19b90eadde6531178b2e657`，`Installed-Size 39514`；`Depends` 为 `libc6 (>= 2.34), libdtk6core (>= 6.7.52), libdtk6widget (>= 6.7.52), libgcc-s1 (>= 3.0), libqt6core6 (>= 6.8.0), libqt6dbus6 (>= 6.8.0), libqt6gui6 (>= 6.2.0), libqt6widgets6 (>= 6.1.2), libstdc++6 (>= 5)`；包内 74 个常规文件、7 条软链（6 条 `/usr/share` 软链 + `librime.so.1` 内部软链）、`md5sums` 74/74；`verify.sh` **11 组检查全部 PASS**（`ALL CHECKS PASSED`）；6 份 `.desktop` 经 `desktop-file-validate` 退出 0；`--version` 输出 `t9-installer 0.1.0.0~alpha1（Qt 6 / DTK 6 (6.7.52)）`、`t9-settings 0.1.0.0~alpha1`；`MANIFEST_VERIFY` 一致（framework=fcitx4）。历史 attempt2 失败日志保留在 `logs/attempt2-*`。
- **UOS 20（Qt5/DTK5，fcitx4-only，T8）**：`.tmp/package-alpha1/uos/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-1_amd64.deb`，**12,086,728 B**，SHA-256 `4bec3dc6b8f3e83756b7cedffd953b4449379b6a39f50b58ccc730eead932375`，`Installed-Size 39292`；`Depends` 仅 Qt5/DTK5 栈（`libc6 (>= 2.14), libdtkcore5 (>= 5.6), libdtkgui5 (>= 5.6), libdtkwidget5 (>= 5.6), libgcc1 (>= 1:3.0), libqt5core5a (>= 5.11.0~rc1), libqt5dbus5 (>= 5.0.2), libqt5gui5 (>= 5.11.0~rc1), libqt5network5 (>= 5.0.2), libqt5printsupport5 (>= 5.0.2), libqt5widgets5 (>= 5.2.0~alpha1), libqt5xml5 (>= 5.0.2), libstdc++6 (>= 5)`），历史 t3 旧规则包混入的 `libboost*1.67`/`libgoogle-glog`/`gflags`/`leveldb`/`marisa`/`opencc2`/`yaml-cpp` 等 UOS-only 库名已消除；包内 74 个常规文件、7 条软链、`md5sums` 74/74；本地 `verify.sh` **255 PASS / 0 FAIL**、远端 `remote-verify.log` **98 PASS / 0 FAIL**；`desktop-file-validate` 6/6 退出 0；`--version` 输出 `t9-installer 0.1.0.0~alpha1（Qt 5 / DTK 5 (5.6.16)）`、`t9-settings 0.1.0.0~alpha1`；`MANIFEST_VERIFY=PASS version=1.4.0+dfsg1-2+lua5.3.6 framework=fcitx4`。旧 t3 旧规则包归档于 `.tmp/package-alpha1/uos/t3-old-rules/`（报告 `report-t3-old-rules.md` 标明被取代），首次远端校验正则误报归档于 `remote-verify-first-run-failed.log`。
- 6 条 `/usr/share` 软链：3 个 `.desktop` → `/usr/share/applications/`，3 个 SVG → `/usr/share/icons/hicolor/scalable/apps/`，均指向 `/opt/apps/cn.org.huansoft.xiaobai-t9-ime/entries/` 对应文件；两包实测通过。`Installed-Size` 与包内文件数、`md5sums`、软链、desktop 校验、`--version` 探针的原始日志分别见两包 `report.md` 与 `logs/`。

### 14.3 独立复审与最终验证（T6/t12）

- **T6 最终独立验证**：`.tmp/final-verify/report.md` 记录 `verify_final.py` 在全新重建后执行结果 `SUMMARY: 289 PASS / 0 FAIL / 289 total`（`logs/independent-checks.log`）。
- **t12 第四轮独立复审**：`.tmp/t17-review/report.md` 给出 `verdict=pass`；R8（安装器/皮肤首屏开关）4 项 ON、3 项 OFF、每页 9 个，与当前 UOS/Deepin 真桌面核验及自检断言一致（R8 已关闭）。
- **文档同步（T4）**：双树 README 与 `docs/` 统一当时的 alpha1-1 口径，标记 alpha2、旧 alpha2 包、t3 旧规则包与 t2 attempt2 失败为历史；UOS 树保留 fcitx4-only、无 fcitx5 依赖与 F1 说明。证据 `.tmp/package-alpha1/docs/report.md`、`verify_docs.py`（可重复执行）；alpha1-2 文档同步见 §15。

### 14.4 限制与已知问题

- 两包仅做解包/元数据/隔离运行时校验，未在真实系统安装/卸载，无 GUI 人工验收；本机与 UOS 均无 `lintian`；UOS 20 仅按 fcitx4 栈验收，未安装/测试/提示 fcitx5。
- **历史 F1（非 t17 回归；本轮 F-C08 已消除，见 §17.5）**：UOS 20 DTK5 下 `DPalette::TextLively` 在浅色背景近白，安装器环境检查页状态列与结论行可读性极低（`linux/installer/src/installer_window.cpp:128,859`）；主树 Deepin 25 正常；UOS 截图与哈希保留未改。alpha1-3 仍保留。**人工验收时确认接受或后续修复**；后续修复需复测并重拍 `installer-page0-check.png`。
- 文档/README 中记录的旧截图哈希、旧翻译 `.ts` 哈希与历史中间包哈希仅作历史基线；最终包、报告与证据哈希以 `.tmp/package-alpha1/docs/report.md` 与 T1/T2/T7/T8 报告实测为准。

## 15. alpha1-2 Rime 部署修复（T0）、双树验证、打包与文档翻译同步（2026-12-25，t1–t12）

本节为当前最终结论：版本口径 **Debian 包 `0.1.0.0~alpha1-2` / 运行时（`version.h`/`--version`）`0.1.0.0~alpha1`（既定设计）**；§10–§14 的计数与包记录为历史。所有工作树改动均未提交（无 git 写），UOS 真机验证未触碰真实 `/home/uos`，官方源补包仅限计划批准的 3 个 Rime 方案包。

### 15.1 T0 根因与修复（t1）

- **根因（UOS 20 真机，用户 m01133 回归）**：UOS 共享 `/usr/share/rime-data` 的 `default.yaml` `schema_list` 8 项中 `bopomofo`/`bopomofo_tw`/`cangjie5`/`terra_pinyin` 4 个 schema 文件缺失——librime-data 各方案包只是 Recommends，而 12-22/12-23 的安装命令均带 `--no-install-recommends`，只装 `librime-data`/`luna-pinyin`/`stroke`；旧安装器只追加 `schema_list/+` 并保留共享清单，导致 `rime_deployer --build` 退出 1。
- **修复（`linux/include/t9linux/rime_patch.h` + `linux/src/install_service.cpp:347` `applyCustomPatches(sharedDirs)` + `linux/installer/src/installer_core.cpp`）**：
  - `analyzeSharedSchemaList(sharedDirs)`：解析共享 `default.yaml`，返回 `parsed`/`listedSchemas`/`availableSchemas`/`missingSchemas`/`error`（只列 `schema_list` 中实际存在 `<id>.schema.yaml` 的项；`schemaFileExists(dirs,id)` 逐目录探测）；
  - `listedSchemaIds(content)`：读 `patch.schema_list` 与 `patch.schema_list/+`（兼容旧文件）；
  - `effectiveSchemaList(sharedAvailable,userSchemaIds,availableDirs,enableSchemaId)`：共享可用项保序 + 用户可用项保留 + 末尾确保 `enableSchemaId`（`xiaobai_simp`）；
  - `mergeEffectiveSchemaList(existing,effective,&merged,&changed,&error)`：写**显式 `schema_list`**、移除 `schema_list/+`、保留其它 patch 键/注释/换行，幂等（第二次 `changed=false`）；
  - 共享 `default.yaml` 不可解析时回退旧 `enableSchema()` 追加行为；`installer_core.cpp:878-932` scheme-enabled 诊断改新文案（“方案 %1 尚未启用；安装时将按共享目录实际可用方案合并写入 %2 的有效 schema_list（不修改 /usr/share/rime-data）；有效方案清单：%3”）。
- **依赖映射（t9，`missingPackageSuggestions` 双路径 + t11 UOS 树补齐）**：显式 `missingSchemaIds` 或自动 `analyzeSharedSchemaList(rimeSharedDataDirs)`；`osPrettyName` 大小写不敏感：UOS/UnionTech→`librime-data-*`、Deepin→`rime-data-*`、其它/空不映射；映射 `bopomofo`/`bopomofo_tw`→`bopomofo`、`cangjie5`→`cangjie5`、`terra_pinyin`→`terra-pinyin`、`stroke`→`stroke`、`luna_pinyin`/`luna_pinyin_simp`/`luna_pinyin_fluency`/`luna_pinyin_tw`/`luna_quanpin`→`luna-pinyin`；未知 schema 跳过；`appendUnique` 去重；**仅建议不自动安装**（`pkexec` 仍须用户确认）。Deepin 包名经 chroot `apt-cache` 核验存在；UOS `librime-data-*` 以 UOS 树映射为准。
- **双树同步（t11）**：5 文件两树逐字节一致（`rime_patch.h`/`rime_patch.cpp`/`install_service.cpp`/`tst_rime_patch.cpp`/`tst_install_service.cpp`）；4 文件既有平台差异（`installer_core.cpp`/`dependency_installer.cpp`/`tst_installer_core.cpp`/`tst_dependency_installer.cpp`，UOS 树含 fcitx4/Qt5 专有内容）。

### 15.2 双树构建与全量 CTest

- **主树（Deepin 25，Qt6/DTK6，Unix Makefiles，TRANSLATIONS=ON）**：`.tmp/t0-uos-rime/deepin/build` configure/build rc=0；CTest **28/28、7028 checks（C++ 6764 + wrapper 264）**，日志 `.tmp/t0-uos-rime/deepin/logs/ctest-verbose.log`（逐项计数见 §3.1）。chroot 内 CTest 需 `setpriv --bounding-set=-dac_override` 降 DAC（否则 `tst_installer_core` :445/:446 权限断言失败）。
- **UOS 20 真机（192.168.4.14，Qt5/DTK5 5.6.16，Ninja，TRANSLATIONS=ON）**：远端 `~/t9-uos/t0-uos-rime/final-build-on` 干净构建；CTest **28/28、7189 checks（C++ 6925 + wrapper 264，8.28 s）**；逐项计数见远端 `~/t9-uos/t0-uos-rime/final-build-on/Testing/Temporary/LastTest.log`（本地副本 `.tmp/t0-uos-rime/impl/uos-logs/uos-final-build-on-LastTest.log`），`impl-on-ctest.log` 仅作为 28/28 与 8.28 s 证据。`TRANSLATIONS=OFF` 首编译失败暴露既有缺陷 `linux/settings/tests/tst_control_center_e2e.cpp:180-184` `#else` 分支缺 `const QString translationsDir;`（:245/:312 编译期引用），t12 两树同步修复（加一行声明，修复后两树 sha256 `b53e35dad88e2a04239ad0e67e2d80673b903532b96df248a954e57cde5b8e08`）；OFF 配置 26/28，`tst_i18n.cpp:172`（期望 2 个翻译目录）与 `tst_install_tree.cpp:336/:337/:355`（期望 en_US 输出英文）为 HEAD 既有失败、与本次改动无关，最终用 `TRANSLATIONS=ON`（28/28）。
- **版本元数据（t10）**：两树 `debian/changelog` 顶层新增 `0.1.0.0~alpha1-2` 条目（T0 修复 + 方案包映射，注明 t17 已含于 alpha1-1；alpha1-1/0.1.0-1 历史保留；两树哈希一致 `77b58244…`）；`tst_package_layout.cpp:358` 包版本断言 alpha1-1→alpha1-2、`:356` 运行时断言保持 alpha1；`version.h` 未动（两树 sha256 `e517e2af…`，`T9_LINUX_VERSION "0.1.0.0~alpha1"`）。

### 15.3 UOS 真机 Rime 部署事务全链路验证（t3）

真 UOS 20（192.168.4.14，`.tmp/ssh.sh`，uos/123）全链路 PASS，报告 `.tmp/t0-uos-rime/uos/report.md`：

- **Phase0**：安装前实时缺失态与 t2 基线完全一致（4 缺失 schema：`bopomofo`/`bopomofo_tw`/`cangjie5`/`terra_pinyin`）。
- **Phase2（缺失态，先于任何 apt 写入）**：`--check` 报 `missingSchemas` 4 项 + `missingPackages` 3 项（`librime-data-bopomofo`/`librime-data-cangjie5`/`librime-data-terra-pinyin`）；`--deps-plan` 只构造不执行；`--install --yes --json` exit 0；`rime_deployer --build` exit 0；`default.custom.yaml` 无缺失 schema、无 `schema_list/+`；共享哈希不变。
- **Phase3（官方源补包）**：`apt` 仅新增 3 包（0 升级、0 卸载、无 fcitx5、无 `dpkg -i`）；`bopomofo_tw` 由 `librime-data-bopomofo` 包落地（另附带 `bopomofo_express`/`cangjie5_express`），共享 schema 共 12 个。
- **Phase4（完整态）**：fresh HOME 9 项 `schema_list` + deployer exit 0；已有配置保留注释/额外键并移除 `schema_list/+`；非 force 二次安装按文档 exit 1（`tst_install_service.cpp:322-325` 断言）；`--force` exit 0 且配置保留、重部署成功。
- **Phase1（打包）**：远端 `dpkg-buildpackage` rc=0，deb `0.1.0.0~alpha1-2` **12,100,996 B**，SHA-256 `53200a12456d19441506b08c69f9c28401e56786334f59a60ae8813d76b41b97`（本地副本 `.tmp/t0-uos-rime/artifacts/uos/` 复核一致）；`rules`/`links` 未改；无 fcitx5 依赖；6 条 `/usr/share` 软链。
- **限制**：F1 未修；deb 未装真机；offscreen/CLI 验证；GUI 未真桌面验收；真实 `/home/uos` 未触碰。

### 15.4 Deepin 25 构建回归与 alpha1-2 打包（t4）

- 快照（tar sha256 `e0314ee7…`）16 关键文件哈希与 t11/t1 冻结值全 MATCH；全新构建 configure/build rc=0；CTest **28/28、7028 checks（≥6885）**；`IMMUTABLE_DISABLE_REMOUNT=true dpkg-buildpackage` rc=0（Deepin `/usr/bin/dpkg` 为 immutable 适配脚本，chroot 裸跑须带该变量）。
- deb `0.1.0.0~alpha1-2` **12,161,568 B**，SHA-256 `f04aa556724923b8b1543f95e68f7d4ee834b357554db09b19f75e469a9b5e4d`，`Installed-Size 39604`，74 文件/7 软链与 alpha1-1 基线一致；`Depends` 无 UOS-only 泄漏（boost/glog/yaml-cpp/opencc2 零命中）；`rules`/`links` 哈希未变。产物 `.tmp/t0-uos-rime/artifacts/deepin/`，报告 `.tmp/t0-uos-rime/deepin/report.md`。
- **Rime 回归**：全新用户 8 共享 + `xiaobai_simp`、`rime_deployer` exit 0；夹具合并保留注释/其它 patch 键、移除 `schema:+` 与不可用方案；幂等（无 `--force` 冲突拒绝 exit 1、`--force` 成功、配置 md5 三次不变）；共享目录与真实 `/home/yxzl` 哈希前后一致（`5dcc16bb…`）；解包 `t9-installer --version`/`--check ready=true` 17 项（pass 10 / info 4 / warning 3 / blocking 0）。

### 15.5 文档与翻译同步（t5，2026-12-25）

- **双树文档**：`README.md`、`docs/{installer,core-library,tool-mapping,packaging,verification,control-center,rime-audit,skin-audit}.md`、`scheme/README.md` 按 alpha1-2 口径同步（显式 `schema_list` 合并语义、UOS/Deepin 方案包映射、包 0.1.0.0~alpha1-2 / 运行时 alpha1、7028/7189 checks、两包哈希、F1/TRANSLATIONS=OFF/setpriv 等限制）；两树保持一致并保留平台差异（UOS 树 fcitx4/Qt5 专有内容）。
- **翻译**：主树 chroot Qt6 `.tmp/toolchain/bin/t9-lupdate`/`t9-lrelease`（`lupdate -no-obsolete -locations none`，WORKING_DIRECTORY=linux/）；UOS 树远端 Qt5 `/usr/lib/qt5/bin/{lupdate,lrelease}`；4 份 `.ts`（`t9-installer_{en_US,zh_CN}`、`t9-settings_{en_US,zh_CN}`）补齐 T1 新增字符串译文，`lrelease` 生成 `.qm`，两树 8 份 `.ts` 均 0 unfinished / 0 obsolete / 0 vanished / 0 空翻译；UOS 更新后的 `.ts`/`.qm` 回写 `.tmp/uos-v20/linux/translations/`；日志 `.tmp/t0-uos-rime/docs/logs/`。
- **限制**：`docs/images` 未重拍（alpha1-2 不改界面结构；截图中版本字样与检查项计数以拍摄时版本为准）；`scheme/default.custom.yaml` 文件内注释仍写旧 `schema_list/+` 语义（该文件不在本轮 in-scope，仅在本报告与 `scheme/README.md` 登记说明）；翻译由代理按上下文补齐，未经母语审校。

## 16. alpha1-3 fcitx4 运行状态判定修复、双树验证、打包与文档翻译同步（2026-12-26，t1/t3/t4/t5）

### 16.1 根因与修复（t1）

UOS 20 原机由 DDE 拉起 fcitx4 后，`fcitx-remote` 无参数调用**退出 0 且 stdout 为 `0`**：`0` 表示守护进程正在运行但未激活/关闭，并非“未运行”。旧实现把输出 `0` 当成未运行，导致控制中心把已运行的 fcitx4 误显示为“未运行”。双树 `FcitxController::isRunning` fcitx4 分支（`linux/src/fcitx_controller.cpp:438-456` 与 `.tmp/uos-v20/linux/src/fcitx_controller.cpp:438-456`）统一改为：

- `fcitx-remote` 退出码非 0 → 未运行（不附加错误）；
- 退出码 0 且 trimmed stdout 为 `0`/`1`/`2` → **运行中**（`0`=未激活/关闭，`1`=未激活，`2`=激活）；
- 退出码 0 但输出为空 → 未运行 + `无法确认 fcitx4 运行状态（fcitx-remote 无输出）`；
- 退出码 0 但输出未知 → 未运行 + `fcitx-remote 返回无法识别的状态输出：...`。

fcitx5 判定逻辑不变；双树 `debian/changelog` 顶层新增 `0.1.0.0~alpha1-3`（两树 sha256 一致 `f89b53459fd7bcd24ff6c80b1196f8a43721243131c4bcaa3cc96da1efef1c01`），`tst_package_layout.cpp:358` 包版本断言改为 alpha1-3、`:356` 运行时断言与 `version.h` 保持 `0.1.0.0~alpha1`；`tst_fcitx_controller.cpp`/`tst_environment.cpp` 新增 fcitx4 状态回归。t1 未新增 `tr()` 字符串，仅改注释与 QStringLiteral 错误文案。报告 `.tmp/fcitx4-fix/impl/report.md`。

### 16.2 双树构建与全量 CTest

- **主树 / Deepin 25（Qt6/DTK6，Unix Makefiles，`TRANSLATIONS=ON`，t4）**：`.tmp/fcitx4-fix/deepin` 全新构建退出 0，CTest **28/28、7054 checks（C++ 6790 + wrapper 264）**，0 failed；中途一次 `tst_skin_store` 偶发失败与本修复无关，后续单项与全量重跑均全绿；`verify-deepin.sh` 返回 0（14 断言全过）。
- **UOS 20 原机 172.16.83.128（Qt5/DTK5，Ninja，`TRANSLATIONS=ON`，t3）**：显式使用 `uos@172.16.83.128`（未用指向 192.168.4.14 的 `.tmp/ssh.sh`），源码同步 tar sha256 `2375ab1a804cd23210544319f5416e1231552c7e9e64c526e5bae16bfbe62c27`，7 个关键文件 sha256 与主树一致；原机全新构建退出 0，CTest **28/28、7215 checks（C++ 6951 + wrapper 264）**，0 failed；`verify-uos.sh` 6/6。
- 两树 `debian/rules`（`e3199935…c94661`）与 `debian/links`（`b9142b1c…4046`）均未改；`TRANSLATIONS=OFF` 的两项 HEAD 既有失败（`tst_i18n.cpp:172`、`tst_install_tree.cpp:336-357`）仍见 §8，最终构建/打包均用 `TRANSLATIONS=ON`。

### 16.3 UOS 原机 172.16.83.128 真实 fcitx4 复核（t3）

- 真实 DDE 拉起 `/usr/bin/fcitx -d 2`，真实 `/usr/bin/fcitx-remote` 返回 status 1、退出 0；`fcitx-remote -r` 重载退出 0；真实 Rime 配置哈希前后一致（未触碰真实用户 Rime 配置）。
- PATH 前置 status0 夹具精确复现工单 `exit 0 + stdout=0`：探针 `fcitx4_status_reload_probe` 输出 `fcitx4_probe_version=0.1.0.0~alpha1-3`、`fcitx4_isRunning=true`、`fcitx4_env_running=true`、`fcitx4_reload_success=true`、`fcitx4_reload_exitCode=0`；`t9-installer --check --json` framework pass（active/selected fcitx4、`selectionValid=true`）。
- 证据：`.tmp/fcitx4-fix/uos/remote-verify.log`、`status0-probe.log`、`status0-check.json`、`status0-check-summary.txt`、`rime-hashes.before`/`rime-hashes.after`、`report.md`。

### 16.4 Deepin 25 打包与双包校验（t4/t3）

- **Deepin 25（t4）**：`.tmp/fcitx4-fix/deepin/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb`，**12,167,928 字节**，SHA-256 `14dec235093ad7b6df0f3f28d17675150208d822d3048a7efdff9034991b26f0`；`changes` `902a4c35a651c59280d521b331ceffe2ed68fdd4e7be74fb3f234c9129c96d71`、`buildinfo` `5d3324157ba95ec5c999f18aae6843c29e28b85b358a07bd1e17d65f601be57b`；Version/Architecture/6 软链/4 QM/3 二进制/Depends 无 UOS-only 依赖泄漏全通过。
- **UOS 20 原机（t3）**：`.tmp/fcitx4-fix/uos/pkg/cn.org.huansoft.xiaobai-t9-ime_0.1.0.0~alpha1-3_amd64.deb`，**12,100,532 字节**，SHA-256 `f6e0c20674ae4e4c9378ce616642abd7972f6f0ce70657c2c82dfa89bc7f0daf`；原机构建与 6 条 `/usr/share` 软链校验通过，`verify-uos.sh` 6/6。
- 两包运行时版本仍为 `0.1.0.0~alpha1`（既定设计）；均未真实安装/卸载、无 `lintian`；F1 当时保留（§8），已由本轮 F-C08 消除（§17.5）。

### 16.5 文档与翻译同步（t5）

- 双树 `README.md`、`docs/{installer,control-center,core-library,tool-mapping,packaging,verification,rime-audit,skin-audit}.md` 统一为 alpha1-3 当前口径与 fcitx4 真实状态判定语义，清理“`0` 视为未运行”“fcitx4 未真机验证”“fcitx-remote -n”等与 UOS 20 已验证事实矛盾的表述；历史小节（§10–§15）保留原版本与哈希。
- 两树 `linux/translations/` 各 4 份 `.ts` + 4 份 `.qm`：按当时最终代码（本轮 t5 见 §17.4）： `lupdate -no-obsolete` 复核活动条目集不变（主树 installer 396×2、settings 709×2；UOS installer 411×2、settings 721×2），8 份 `.ts` 均 0 unfinished / 0 obsolete / 0 vanished / 0 空翻译；`lrelease` 生成 `.qm`，`tst_i18n` 105 checks 通过。源码中仍存在的旧“未验证”可见字符串属本轮 out of scope，未修改。
- 校验脚本 `.tmp/fcitx4-fix/docs/check-docs.sh` 返回真实退出码；报告 `.tmp/fcitx4-fix/docs/report.md`。

## 17. UOS 控制中心全量审计修复与最终双端验证（当前轮次，t1–t27 / t26 / t27）

本节为当前最终结论；§1–§16 为历史版本与历史计数基线（alpha1-3 及更早），其中明确标注为「历史」的段落不再代表当前代码。Debian 包版本仍冻结为 **`0.1.0.0~alpha1-3`**（运行时/`version.h`/`--version` 仍 `0.1.0.0~alpha1`，约定设计），本轮未重打 `.deb`、未改 `debian/changelog`（契约 §2.10）。范围 F-C01..F-C15 / F-01..F-07，主树与 `.tmp/uos-v20` 双树同步；证据根目录 `.tmp/uos-control-center-audit/`。

### 17.1 最终构建与 CTest 计数（两树全绿）

- **主树 / Deepin 25（Qt 6.8.0 / DTK 6.7.52 / fcitx5 / librime 1.17.0）**：t27 在全新 `.tmp/uos-control-center-audit/verify/deepin-build-fc03-r3` 上执行 `.tmp/toolchain/bin/t9-cmake -S linux -B .tmp/uos-control-center-audit/verify/deepin-build-fc03-r3 -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DT9_QT_MAJOR=6 -DT9_DTK_MAJOR=6 -DT9_BUILD_SETTINGS=ON -DT9_BUILD_INSTALLER=ON -DT9_BUILD_TESTS=ON -DT9_BUILD_TRANSLATIONS=ON -DT9_LRELEASE_EXECUTABLE=/usr/lib/qt6/bin/lrelease -DT9_LUPDATE_EXECUTABLE=/usr/lib/qt6/bin/lupdate`，随后 `--build ... -j2` 与 `.tmp/toolchain/bin/t9-run setpriv --bounding-set=-dac_override ctest --test-dir /mnt/.tmp/uos-control-center-audit/verify/deepin-build-fc03-r3 -V`：配置/构建/测试全部退出 0，**28/28 通过、7220 checks = 6956 C++（27 项 QtTest）+ 264 Python 包装器**（15.18 s）；`tst_install_service` 独立直跑 291 checks PASS。t27 前后 326 条源码+文档快照（主树 163 + UOS 树 163）逐字节一致，锚点 `linux/settings/src/skin_page.cpp` sha256 `78162164…`、`linux/settings/src/settings_instance_activation.h` `f212c1b7…`、`linux/settings/tests/tst_control_center_e2e.cpp` `dd763397…`。证据 `.tmp/uos-control-center-audit/verify/deepin/final-report-after-fc03-r3.md` 与 `logs/V/t27-{configure,build,ctest,checks,tst-install-service,qt6-perm-probe}.*`。
- **UOS 20 原机（172.16.83.128，uos-PC，Qt 5.11.3 / DTK 5.6.x / fcitx4 / librime 1.4.0）**：t26 以 197/197 文件 sha256 一致的 `.tmp/uos-v20` 同步到远端构建目录；`cmake -S $RDIR/src/linux -B $RDIR/build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DT9_QT_MAJOR=5 -DT9_DTK_MAJOR=5 -DT9_BUILD_SETTINGS=ON -DT9_BUILD_INSTALLER=ON -DT9_BUILD_TESTS=ON -DT9_BUILD_TRANSLATIONS=ON -DT9_LRELEASE_EXECUTABLE=/usr/lib/qt5/bin/lrelease -DT9_LUPDATE_EXECUTABLE=/usr/lib/qt5/bin/lupdate`、`ninja -C $RDIR/build -k 0 -j4` 退出 0（127/127 目标，0 error）；显式传入会话总线 `DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus T9_TEST_TMP="$RDIR/build/ctest-tmp-final" ctest --test-dir "$RDIR/build" --output-on-failure -V` 退出 0、**28/28 通过、7329 checks = 7065 C++ + 264 Python 包装器**（19.71 s）。证据 `.tmp/uos-control-center-audit/verify/uos/final-report-after-fc03.md` 与 `logs-after-fc03-r3/`、`logs-r3/`。
- **逐项 checks 对照（本轮最终值）**：

| 测试 | 主树 | UOS 20 | 测试 | 主树 | UOS 20 |
| --- | ---: | ---: | --- | ---: | ---: |
| `tst_xdg_paths` | 61 | 61 | `tst_settings_core` | 303 | 303 |
| `tst_executables_process` | 87 | 87 | `tst_settings_ui` | 486 | 486 |
| `tst_fcitx_profile` | 112 | 112 | `tst_t9_settings_page` | 467 | 467 |
| `tst_rime_patch` | 239 | 239 | `tst_skin_store` | 1009 | 1009 |
| `tst_transaction` | 166 | 166 | `tst_skin_page` | 664 | 664 |
| `tst_environment` | 97 | 113 | `tst_onboard_background` | 153 | 153 |
| `tst_fcitx_controller` | 162 | 162 | `tst_tray` | 158 | 158 |
| `tst_onboard_adapter` | 80 | 80 | `tst_control_center_e2e` | 80 | 80 |
| `tst_onboard_layout` | 1160 | 1160 | `tst_installer_core` | 322 | 404 |
| `tst_window_platform` | 42 | 42 | `tst_installer_offscreen` | 101 | 108 |
| `tst_rime_deployer` | 144 | 144 | `tst_install_tree` | 137 | 137 |
| `tst_rime_runtime` | 84 | 84 | `tst_i18n` | 105 | 105 |
| `tst_dependency_installer` | 78 | 82 | `tst_package_layout` | 168 | 168 |
| `tst_install_service` | 291 | 291 | `tst_onboard_wrapper` | 264 | 264 |

- UOS 与主树平台差异集中在 `tst_environment` +16、`tst_dependency_installer` +4、`tst_installer_core` +82、`tst_installer_offscreen` +7（fcitx4/UOS 探测与包映射差异），其余逐项一致。Qt5/DTK5 构建曾遇 3 项平台阻塞并已修复：t13 `skin_page.cpp:604` `DComboBox` 双继承 `currentIndexChanged` 歧义（`static_cast<QComboBox*>` + 显式信号指针）、t14 `settings_instance_activation.h:160` `qApp`（DTK5 `DApplication*` 重定义）改为 `new QLocalServer(QCoreApplication::instance())`、t16 `tst_control_center_e2e.cpp:419/464` 补 `#include <QElapsedTimer>` 与 `#include <cstring>`。

### 17.2 核心契约与运行时修复（F-C01/02/05/06/07/10/11/12）

- **部署/重载互斥（F-C01/10）**：`DeployMutex` 基于 `XdgPaths::deployLockFilePath()`（`$XDG_STATE_HOME/t9linux/deploy.lock`），跨进程与跨线程锁定整个「部署 → fcitx 重载/重启」窗口，不锁 `userdb`/`LOCK`；等待上限 `kDeployMutexWaitMs=1500`，命令超时 `kCommandTimeoutMs=30000`、部署 `180000`。`installRimeRuntime` 锁竞争或重启失败均返回 `ok=false` 并给出「需手动重启 fcitx」提示。
- **fcitx4 停止→部署→启动（F-C02/03 核心流程、F-06）**：同批次「部署并重载」经 `fcitx-remote -e` → 轮询 `isRunning` 为 false（`kStartWaitAttempts=30` ×100ms）→ `rime_deployer --build` → `fcitx -d`，不再调用 `fcitx-remote -r`（避免 59ms 二次重建）；结果文案同时说明 Rime 重新部署与 fcitx 重启读取新配置，单独「重载」按钮仍走 `runReload()`。失败返回纯中文「部署失败，且重新启动 %1 失败：%2」，不误报成功。
- **取消提交后自动回滚（F-C05）**：写文件提交前的 `FileTransaction` 原子性不变；提交后部署/重载失败保留已保存三个文件、`out.ok=false`，文案区分「已保存/未生效」并提示「可重试或手动重启 fcitx」。`resetDefaults` 仅在 `!(out.deployed && out.reloaded)` 时追加「恢复后的值在下次部署/重载 fcitx 后生效」。
- **重载状态判定（F-C11）**：`runReload()` 检查真实 `lastLoadOk_`，不再仅凭命令退出码显示成功。
- **POSIX 权限安全写入（t22/t25）**：只读目标（0444）由 `FileTransaction::writeFile` 在 `recordOriginal` 备份原内容与原始 `::stat().st_mode & 0777` 后临时放开写权限、提交后按原 mode 校准；`posixFileMode()` 统一读取 mode，不把 `QFileInfo::permissions()` 的 `QFlags` 数值误当 POSIX mode（UOS Qt5.11 曾致 0644→0104）。`install_service.cpp` 与 `transaction.cpp` 双树一致。
- 审计操作日志 `[t9-settings-operation]` 与核心实现见 `.tmp/uos-control-center-audit/impl/core/report.md` 与 `t3` 双树 26 个 inScope 文件 sha256 一致清单。

### 17.3 F-C03 librime 1.4.0 版本化绑定适配与真实产品链路（t2/t17/t22/t25/t26）

- **上游模板与共享版本判据**：上游 `scheme/xiaobai_simp.schema.yaml:304-313` 保持 10 条 `send_sequence: "{N}{Return}"` 不改（Deepin 25 librime 1.17 原样使用）。核心库 `linux/include/t9linux/rime_patch.h:37,47` 提供共享 `rimeSupportsSendSequence(const QString&)`（版本 ≥1.5 为真，空/未知/<1.5 为假）与 `adaptSchemaBindingsForLibrime(...)`；librime 1.4.0 的 `key_binder` 无 `send_sequence`，`send:` 仅接受单键 `KeyEvent`，无法等价实现自动附带 Return（t2 隔离对照探测，`.tmp/uos-control-center-audit/probe-rime-bindings.md`）。
- **安装器与 SettingsStore 两处适配**：安装器 `installWithRunner` 在写入用户目录 `xiaobai_simp.schema.yaml` 时按探测到的 librime 版本仅改写 `key_binder/bindings` 内 10 条为 `{accept: N, send: N, when: always}`（N=1..9,0），保留其余字节/缩进/注释与文件权限；≥1.5 或未知版本按共享判据处理（≥1.5 原样复制）。受管 `xiaobai_simp.custom.yaml` 由 `SettingsStore::bindingsLines` 共用 `rimeSupportsSendSequence`，1.4.0 同样为 10 条 `send:N`、0 条 `send_sequence`，保留 `has_menu` 的 `KP_1`–`KP_9` 与其它绑定。已有用户 schema 模板随安装器按版本覆写适配（事务内按 `::stat().st_mode & 0777` 保留权限，0444 只读目标可写并还原）；已有用户 `custom.yaml` 在应用设置时按版本重写受管绑定并保留其它 patch 键。
- **已裁决降级限制**：1.4.0 数字键 `handled=1` 但不自动附带 Return，建议使用小键盘数字键或 Onboard 九宫格输入 T9 编码；不宣称全平台等价。
- **t26 真实产品链路证据（取代 t7 缺陷 fixture）**：t7 的 `check-fc03.sh` fixture 仅替换 9/0 两条、留下 1..8 条并自造 `#51..#58` 告警，**不作为 F-C03 通过依据**。t26 在 UOS 20 原机执行隔离产品链 `t9-installer --install --yes --json --framework fcitx4` → 用户 `xiaobai_simp.schema.yaml` mode 644、10751 B、`send_sequence:` 0、10 条 `{accept: N, send: N, when: always}`（与 stage 源模板 10960 B 差异仅 10 行适配 + 末行换行，`logs-after-fc03-r3/f-c03-schema-diff.txt`）→ librime 1.4.0 `rime_key_probe` exit 0、`invalid key binding` 0、4 个数字键 handled=1（`logs-after-fc03-r3/f-c03-engine-install.log`）→ 产品 `SettingsStore`/`SettingsService` 探针 `CUSTOM1 bytes=3388 send_sequence=0 bindings=38`、`IDEMPOTENT ok=1 changed=0 bytes_equal=1`、`PRESERVE extra_kept=1 send_sequence=0 bindings=38`（`logs-after-fc03-r3/f-c03-settings-probe.log`）、重部署 exit 0 且引擎日志 0 invalid key binding（`f-c03-deploy-after-settings.log`、`f-c03-engine-after-settings.log`）。Deepin 25 librime 1.17 保持 `send_sequence` 无回归（t27）。

### 17.4 UI/桌面层与翻译同步（F-C04/08/11/13/14、t5）

- **F-C04**：`settings_page.h` 内嵌 `PageBusyGuard` RAII 单飞守卫，状态页/诊断页/T9 页同步写路径串行化，无 `processEvents(AllEvents)`（仅 `ExcludeUserInputEvents`）。
- **F-C08**：两树 7 处状态文字 `DPalette::TextLively` → `TextTitle`（`status_page.cpp:519`、`t9_settings_page.cpp:674`、`diagnose_page.cpp:396`、`skin_page.cpp:943,982,2024`、`installer_window.cpp:129,336,860`），0 处 `TextLively` 残留；诊断列表委托的级别着色 `TextLively`/`TextWarning`/`TextTips` 属于日志级别语义、非 F-C08 目标。`docs/control-center.md`、`docs/verification.md` 中「F1 当前存在」表述已改为历史并标明已消除。
- **F-C13**：`QLocalServer` + `fcntl`（`XdgPaths::settingsInstanceLockFilePath()`，5×40ms 重试）实现控制中心第二实例激活既有窗口并退出 0（`--screenshot`/测试排除），UOS 真机 `logs/f-c13.log` `before_windows=1`、`second_exit=0`、`after_windows=1`、`active_window=121634830==target_window`，单 PID 49593。
- **F-C14**：3 个 `.desktop` 的 `StartupWMClass` 精确匹配 `app_identity.cpp` 的 `t9-installer`/`t9-onboard`/`t9-settings`；UOS `xprop` 实测 `WM_CLASS(STRING) = "t9-installer", "t9-installer"` 与 `"t9-settings", "t9-settings"`，`journal` 无 `Get icon faild`，dock `wmClass` 正常。
- **t5 翻译同步**：以 `.tmp/toolchain/bin/t9-lupdate` / `t9-lrelease`（真实 `/usr/lib/qt6/bin/{lupdate,lrelease}`）对双树 8 份 `.ts` 执行 `-no-obsolete -locations none` 更新与 `-silent` 编译，16 条新增界面文案（SettingsService 12 + T9SettingsPage 4）补齐 zh_CN/en_US；8 份 `.ts` 全部 0 unfinished / 0 obsolete / 0 空译 / 0 既有译文丢失，16 次 `t9-lrelease` 全部退出 0；二次 `lupdate` 0 新增/0 移除且 sha256 不变。活动条目：主树 installer 396×2、settings 722×2；UOS installer 411×2、settings 731×2。两树 sha256 差异源于平台/契约差异（Deepin fcitx5/Qt6 vs UOS fcitx4/Qt5），详见 `.tmp/uos-control-center-audit/impl/translations/report.md`。

### 17.5 UOS 真桌面可读性、截图与隔离边界（t7 / t26）

- **F-C08 对比度实测**（t7 `logs/f-c08-contrast.log`）：安装器状态列 5.57:1、结论行 5.66:1、标题栏 19.77:1；控制中心状态列 7.48:1、结论行 13.57:1、标题栏 19.77:1，全部 ≥4.5:1，历史 F1 消除。重拍图 `.tmp/uos-control-center-audit/verify/uos/screenshots/f-c08-installer-page0.png`（170076 B）与 `f-c13-settings-page0.png`（134680 B）；历史 UOS 图 `docs/images/installer-page0-check.png`（`725995071a8a…`）仅作 F1 对比基线。t26 深色聚焦态对比度 5.90/9.07/8.43:1（`logs-r3/f-c08-contrast-dark-focused.log`），截图 `screenshots-r3/f-c08-isolated-installer-focused.png`（157589 B）。
- **F-C10 性能**：`logs/f-c10.log` `cold_start_ms=140`。
- **隔离边界**：真实用户 `~/.config/fcitx/rime` 68 个配置文件前后逐字节未变；`/usr/share/rime-data/default.yaml` sha256 `21e3128f4848aaaf77786527c6983f970fe23ffafa042a76626a7c63a779324b` 未变；dpkg 日志计数不变；无 apt/dpkg/git 写。t26 产品 `SettingsService` 执行 fcitx4 停启导致真实 fcitx PID 1878→76108，真实 `xiaobai_simp.userdb` 发生 LevelDB 自动恢复（68→71 文件，仅 userdb `LOG`/`MANIFEST`/`lost`/`000003.ldb`，非脚本直接写）。
- **t7 桌面证据复用哈希依据（t26 §4.1）**：`skin_page.cpp 78162164…`、`settings_instance_activation.h f212c1b7…`、`tst_control_center_e2e.cpp dd763397…`、`settings_service.cpp ce611382…`、`installer_window.cpp 3265b5eb…`、`tst_settings_ui.cpp 68cad5c8…`、`settings.desktop d05adc89…` 在 t7 与 t26 间一致，故 F-C08/F-C13/F-C14 真桌面结论与截图沿用 t7。

### 17.6 文档同步范围与边界（t8 / t20）

- 双树同步 `README.md`、`docs/control-center.md`、`docs/core-library.md`、`docs/installer.md`、`docs/rime-audit.md`、`docs/tool-mapping.md`、`docs/verification.md`（本节 §17 在两树逐字节一致，符合契约 §5.1）；`docs/packaging.md` 因 §2.10 打包边界冻结仅保留历史计数说明；`docs/licensing.md`、`docs/skin-audit.md`、`scheme/README.md` 平台/历史差异保留。
- 当前口径统一为 7220 / 7329 checks 与 t5 翻译计数，清除「自动回滚」「F1 当前存在」等与修复后代码冲突的现在时表述；历史小节（§10–§16）保留原版本与哈希并显式标为历史。UOS 工作树保留 fcitx4/Qt5 平台差异与历史截图口径，未机械覆盖。
- 证据 `.tmp/uos-control-center-audit/impl/docs/report.md`、`delta-report-fc03.md` 与 `logs/`。

### 17.7 已知限制与未覆盖项（含 i18n 边界）

- **UOS 会话 D-Bus 波动**：SSH 会话未显式传 `DBUS_SESSION_BUS_ADDRESS` 时 `tst_control_center_e2e` offscreen 单实例探针偶发 15 s 超时（`FAIL single-instance probe: process did not complete (started=1 finished=0 stderr=timeout)`，`tst_control_center_e2e.cpp:437-438`，1~3/80）；显式传真实 session bus 后稳定 28/28。主树 offscreen 亦见偶发超时，属 QLocalServer/进程启动时序波动，非代码回归。
- **真实 userdb 自动恢复**：t26 产品 SettingsService 停启 fcitx4 触发真实 `xiaobai_simp.userdb` LevelDB 自动恢复（68→71 文件），所有配置文件逐字节未变；真实用户 fcitx 学习增益在硬保护下未注入（仅隔离夹具 + CTest）。
- **翻译边界（队长 i18n 裁决）**：F-C13 单实例失败诊断 `linux/settings/src/settings_instance_activation.h:134,153-154,163`（双树）使用中文 `QStringLiteral` 并由 `linux/settings/src/main.cpp:143-144` 输出到 stderr，连同既有 337 处中文 `QStringLiteral`（主要为 `skin_store` 内部诊断/告警）属 CLI/内部诊断，不纳入界面翻译范围；**不得描述为已国际化**。源码中少量旧「fcitx4 未实机验证」可见文案同样属本轮 out of scope（未改源码）。
- **真机与打包边界**：未重新打包 `.deb`、包版本仍 alpha1-3，`tst_package_layout`/`tst_install_tree` 仍为 alpha1-3 断言；真实桌面人工键入/切换、真实 `.deb` 安装/卸载、深色主题/1.5× 缩放仍未验收。无 apt/dpkg/git 写、无密码泄露。
