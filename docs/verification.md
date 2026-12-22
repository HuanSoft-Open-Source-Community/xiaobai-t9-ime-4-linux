# 集成验证报告（t9 审计闭环：t18 二次独立复审通过；构建、安装树、隔离部署、Qt 5.12 API 兼容与安全合规）

本文记录“小白 T9 Linux 迁移原型”在 Deepin 25（Qt 6 / DTK 6、fcitx5、glibc 2.38）上的最终统一复验与两轮独立复审：t16 干净构建与全量测试（16/16、71.56 s，日志归档于 `.tmp/repair2-run/logs/t16-build.log`）、安装前缀隔离（R1）、隔离 XDG 目录下的安装/启用/部署/探针/卸载与失败回滚、fcitx5 运行状态判定（R5）、Qt 5.12 API 兼容整改（R8）、宿主不变性、安全合规静态扫描与真实 GUI 截图索引（R4/R6）；t17 仅去掉 `linux/src/fcitx_controller.cpp:122` 兼容性注释中的 `Qt::` 前缀（避免字面 grep 误命中，无行为变化），并从空构建目录重新执行统一构建与全量 CTest（49.43 s、2038 checks 不变）；t18 由 reviewer 二次独立复审并给出 **verdict=pass**（干净构建 `.tmp/t18-build` 重新 configure/build，CTest 16/16、46.55 s，自解析 `LastTest.log` 16 项 checks 合计 2038；隔离 XDG 复跑安装 23 路径、真实 `rime_deployer` 探针 `KP_6 KP_4` → `preedit=[64]`、卸载恢复与失败回滚、宿主/哈希核对不变），**R7/R8 已关闭（t18 复审通过），R1–R6 无回归**。安装/部署/回滚的完整原始记录来自 t14（见 §4），t16/t18 复核见 §3.2、§3.5、§4.6；t18 证据位于 `.tmp/t18-logs/`、`.tmp/t18-run/logs/` 与 `.tmp/t18-rollback/logs/`。

- 验证范围：仅当前 Deepin 25（DTK6/Qt6、fcitx5）环境。**Qt5/DTK5、fcitx4、glibc 2.28 未构建或实测**，仅保留代码级兼容设计与未验证声明。
- 所有临时文件与构建产物只写入 `.tmp/`、`linux/build*`（均被 `.gitignore` 忽略）；交付截图副本位于 `docs/images/`。**未执行任何 git 写操作。**
- 复现入口：使用顶层统一构建目录（`linux/scripts/build.sh --build-dir .tmp/repair2-build`；t18 独立复审使用 `.tmp/t18-build`）；沙箱内通过 `.tmp/toolchain/bin/t9-*` 包装器调用宿主 Deepin 25 工具链，真实系统可直接用 `cmake`/`ctest`。

## 0. 复审发现整改对照（R1–R8）

状态：R1–R6 已关闭（t15 复审通过）；R7/R8 已关闭（t18 复审通过）；t18 二次独立复审结论为 pass（R1–R6 无回归）。

| 编号 | 来源发现 | 整改与复验证据 | 最终状态 |
| --- | --- | --- | --- |
| R1（high） | `cmake --install` 未安装 `scheme/`；Onboard 安装目录与安装器搜索目录不一致，仅靠编译期源码路径兜底 | CMake 将 `scheme/` 安装到 `share/t9linux/scheme`（22 个文件）并将 Onboard 资源安装到 `share/t9linux/onboard`（2 个文件）；安装器搜索候选与安装布局一致。t16 将干净构建 `.tmp/repair2-build` 安装 45 个文件到 `.tmp/repair2-prefix`，在源码树外用前缀二进制 `--check --json` 得到 `ready=true`、`scheme.fileCount=19`、`schemeDir`/`resourcesDir` 均指向前缀且有效；t14 临时移开源码 `scheme/` 与 `linux/resources/onboard/` 的复验仍记录在 `.tmp/repair-run/logs/prefix-check-nosource.json`（源码已按哈希恢复）。`tst_install_tree` 69 checks PASS；见 §3.2。 | 已关闭（t15 复审通过） |
| R2（medium） | `docs/installer.md` 中安装器资源环境变量名与实现不符 | `docs/installer.md` 及 README 已统一为 `T9_INSTALLER_SCHEME_DIR` / `T9_INSTALLER_RESOURCES_DIR`（显式设置优先于候选搜索）；全仓文档旧变量名 grep 0 命中，见 §3.4。 | 已关闭（t15 复审通过） |
| R3（medium） | 在线诊断 23 项、离线 21 项，文档多处只写 21 项 | 代码与离线截图口径确认：离线 21 项、在线 23 项（在线额外 `input-method`、`current-schema`）；README、`docs/control-center.md`、`docs/tool-mapping.md` 与本报告均已区分离线/在线，`tst_settings_core` 在线项数断言（182 checks PASS），见 §3.1、§7。 | 已关闭（t15 复审通过） |
| R4（high） | 交付/在线截图中 T9 已勾选项状态不可见 | 由独立审查 t9 发现，gui-settings（t12）修复并在 `pages.cpp` 以自绘指示框与状态文本双重表达；`docs/images/settings-t9.png` 于 19:38 重新生成（1000×780，sha256 `51c45cb1c44ad856fefc44a4b262581487055b33fcb129ced13b6fb5e973a767`）。t14 读取该图确认已选为蓝底白勾 + `已开启`、未选为空心框 + `已关闭`、禁用态可辨；t16 复验该文件 SHA-256 未变，干净构建 `.tmp/repair2-build` 的 `tst_settings_ui`（181 checks PASS）新生成的 `t9.png` 亦复现状态区分。本轮未修改 T9 页界面代码。 | 已关闭（t15 复审通过） |
| R5（medium） | `fcitx5-remote --check` 在无可用会话总线/无 fcitx5 进程时返回退出 0、stdout `1`，旧逻辑误报运行中并出现 `reloaded=true` | `FcitxController::isRunning()` 改为结合退出码、`--check` 输出、会话总线可连性与 `/proc` 中 fcitx5 进程证据判定；`reload()` 内部先确认运行状态，安装/卸载/设置服务在调用前另有确认。t16 在无会话总线、无 fcitx5 进程的隔离目录 `.tmp/repair2-run/nobus` 复跑：`--check` 与 `--install` 均不误报运行，安装成功且 `reloaded=false`、告警“fcitx 未在运行，已跳过重载”；有可用总线的真实运行 fcitx5 重载仍未实测，见 §4.6、§8。 | 无总线/未运行场景已关闭（真实运行重载未验证） |
| R6（low） | 窗口默认尺寸与文档不一致；截图核对措辞失实 | 安装器窗口默认 `resize(940,760)` 与交付 4 张 940×760 截图一致；控制中心 4 张 1000×780；本报告改为“逐张目检（代理目检，非人工验收）”，并如实写明 R4 由独立审查发现后修复重生成；旧尺寸与旧核对措辞已从文档清除（§3.4）。 | 已关闭（t15 复审通过） |
| R7（low） | `docs/verification.md` 将 16 项 CTest 检查总数记为 2043，与逐项之和 2029 不一致 | 以干净构建 `.tmp/repair2-build/Testing/Temporary/LastTest.log` 重新统计：R8 前 16 项合计 2029（逐项表不变）；R8 为 `tst_fcitx_controller` 增加 9 个检查后，最新合计 **2038**（16 项逐项数字均与 LastTest.log 一致）。README、`docs/{installer,control-center,tool-mapping}.md` 与本报告的当前统计均更新为 t17 复验实测（CTest 16/16、49.43 s、2038 checks、`tst_fcitx_controller` 140 checks；t16 首轮 71.56 s 归档仅作历史）；过期总数 2043 仅作历史注记保留（本整改说明、README 与 §3.1），不再作为当前统计值。t18 独立复审在干净构建 `.tmp/t18-build` 中复验 CTest 16/16、46.55 s，自解析 `LastTest.log` 16 项合计仍为 2038 checks，与文档当前统计一致（`.tmp/t18-logs/ctest.log`、`.tmp/t18-build/Testing/Temporary/LastTest.log`）。 | 已关闭（t18 复审通过） |
| R8（medium） | `FcitxController::sessionBusReachable` 使用 `split(..., Qt::SkipEmptyParts)`（Qt 5.14+），与 Qt 5.12 最低声明不兼容 | 移除两处 `Qt::SkipEmptyParts`，改用默认单参数 `split(separator)` 后手动跳过空项（`splitSkipEmptyParts`），保持空段、空键值与尾部无效段跳过的语义；`linux/CMakeLists.txt` 与 `linux/cmake/t9linuxConfig.cmake.in` 的 Qt5 5.12 / Qt6 6.0 最低版本声明不变。`tst_fcitx_controller` 新增空段/空键值场景 3 组（+9 checks，总 140）PASS；`linux/src`、`linux/tests` 中无 `Qt::SkipEmptyParts`/`Qt::KeepEmptyParts` 字面量或 API 调用，仅 `linux/src/fcitx_controller.cpp:122` 保留 1 行兼容性注释说明避免使用这些 Qt 5.14+ 重载参数（t17 仅去掉注释中的 `Qt::` 前缀以免字面 grep 误命中，无行为变化）。仅代码级兼容验证：环境无 Qt5.12/DTK5 工具链，未实际用 Qt5 构建；t18 独立复审确认 `tst_fcitx_controller` 140 checks PASS、`linux/src` 与 `linux/tests` 中无该枚举字面量或 API 命中，Qt5 5.12 / Qt6 6.0 最低版本声明未改，见 §8。 | 已关闭（t18 复审通过） |

## 1. 结论摘要

| 项目 | 结果（t18 二次独立复审通过；t16/t17 实测延续） |
| --- | --- |
| t18 二次独立复审（最终结论） | **verdict=pass**：R7/R8 关闭，R1–R6 无回归；干净构建 `.tmp/t18-build`、CTest 16/16（46.55 s、2038 checks，`.tmp/t18-logs/ctest.log`、`.tmp/t18-build/Testing/Temporary/LastTest.log`）；隔离 XDG 复核安装/探针/卸载/回滚与宿主、哈希不变，见 §3.5 |
| 干净统一构建与回归（`.tmp/repair2-build`、`.tmp/t18-build`） | `BUILD_EXIT=0`；CTest **16/16 通过**：t17 复验 49.43 s（`.tmp/repair2-build.log`，16 个测试共 **2038** 个检查项全部 PASS，`.tmp/repair2-build/Testing/Temporary/LastTest.log`），t18 独立复审 46.55 s（`.tmp/t18-logs/ctest.log`，自解析 `.tmp/t18-build/Testing/Temporary/LastTest.log` 逐项合计同为 2038）；t16 首轮 71.56 s 归档于 `.tmp/repair2-run/logs/t16-build.log`，见 §3.1、§3.5 |
| 安装前缀隔离（R1） | `cmake --install` 落盘 45 个文件到 `.tmp/repair2-prefix`；源码树外 `--check --json` 为 `ready=true`（通过 10、提醒 3、阻塞 0、信息 4）、`scheme.fileCount=19`、方案与 Onboard 选中路径均为前缀且有效；`scheme/` 副本 diff 0 差异；t14 源码移开复验仍保留；t18 独立复审另安装 45 文件到 `.tmp/t18-prefix`（源码 `scheme/` 与 `linux/resources/onboard/` 副本 diff 0），在源码树外经隔离 XDG 复跑 `--check --json` 得 `ready=true`（pass 11/warn 2/block 0/info 4）、`scheme.fileCount=19`、`schemeDir`/`resourcesDir` 均指向前缀，见 §3.2、§3.5 |
| 隔离 E2E 安装 + 真实 `rime_deployer` 部署（t14，`.tmp/repair-e2e`） | 退出码 0；事务 `20261221-143122-f35fb00e`；`deployed=true`、`rolledBack=false`、`reloaded=false`；23 个路径写入；探针 `KP_6 KP_4` 得到 `preedit=[64]` 与 7 个候选（你/呢/日/米/兒/迷/擬），见 §4.2–4.3 |
| 隔离 E2E 卸载恢复（t14） | 退出码 0；`restoredPaths` 23 项；用户 `default.custom.yaml` 与 `profile` 与原夹具逐字节一致；方案与 Onboard 用户文件移除；`reloaded=false`，见 §4.4 |
| 失败回滚（t14，真实部署器失败） | 退出码 1；`deployed=false`、`rolledBack=true`、`writtenPaths=[]`；用户原配置与原件 SHA-256 一致；事务 `20261221-143351-272cabb2` 留作审计，见 §4.5 |
| 隔离 E2E 安装 + 真实探针（t18 独立复审，`.tmp/t18-run`） | 退出码 0；事务 `20261221-171341-fb15c675`；23 个路径写入；`deployed=true`、`rolledBack=false`、`reloaded=false`；告警含“fcitx 未在运行，已跳过重载”；真实部署器探针 `KP_6 KP_4` 得 `preedit=[64] cursor=2` 与 5 个候选（你/呢/日/米/兒），见 §3.5、`.tmp/t18-run/logs/{install.json,probe.out}` |
| 隔离卸载与失败回滚（t18 独立复审） | 卸载退出码 0、`restoredPaths=23`，用户 `default.custom.yaml` 与 `profile` 逐字节恢复；失败注入回滚 `rolledBack=true`、`writtenPaths=[]`、事务 manifest `rolled_back`、原 3 文件 SHA-256 一致，见 §3.5、`.tmp/t18-run/logs/uninstall.json`、`.tmp/t18-rollback/logs/{install-force.json,before.sha}` |
| fcitx5 无总线/未运行路径（R5，t16 复跑） | `.tmp/repair2-run/nobus`：`--check --json` 退出码 0：`ready=true`、通过 11、提醒 2、阻塞 0、信息 4；`--install --yes --json` 退出码 0：事务 `20261221-161740-ab6a5bbb`、`deployed=true`、`reloaded=false`、23 路径、告警“fcitx 未在运行，已跳过重载”；t18 独立复审在 `.tmp/t18-run` 重跑同一无总线路径，`check-final.json`/`install.json` 同样 `ready=true`、`deployed=true`、`reloaded=false`、23 路径，见 §3.5、§4.6 |
| Qt 5.12 API 兼容（R8） | `linux/` 中无 `Qt::SkipEmptyParts`/`Qt::KeepEmptyParts` 字面量或 API 调用，`linux/src/fcitx_controller.cpp:122` 仅 1 行兼容性注释说明避免使用这些 Qt 5.14+ 重载参数；`sessionBusReachable` 使用默认单参数 `split` 后手动过滤空项，新增 3 组空段/空键值用例；`tst_fcitx_controller` 140 checks PASS；Qt5/DTK5 实际构建未验证；t18 独立复审确认 `tst_fcitx_controller` 140 checks PASS、`linux/src` 与 `linux/tests` 中无该枚举字面量或 API 命中且最低版本声明未改，见 §3.1、§3.5、§8 |
| 宿主不变性 | 6 个受检路径（4 个存在，`~/.config/onboard` 与 `~/.local/share/onboard` 记录 `MISSING`）安装前后快照均 251 行、排序后 `diff` 为空；t16 只读复核共享 `default.yaml` SHA-256 `dd55653a…a45382` 与 size=1365/mtime=1650618463/ctime=1796785054/inode=45485625/mode=644 未变，8 张截图 SHA-256 未变；t18 独立复审 6 路径快照 `host-before.txt`/`host-after-final.txt` 均 18036 B、`host-final.diff` 0 B，`default.yaml` SHA-256/stat 与 8 张截图哈希未变，见 §3.5、§5、§7 |
| 安全合规静态扫描 | 禁止实现 0 命中；仅 4 处否定性注释/文案、1 处词典自然词条；仓库脚本仅 `linux/scripts/build.sh`；无 `/dev/input`、`uinput` 或模拟输入工具；测试夹具不调用输入模拟；t18 独立复审确认禁止实现 0 命中、交付集无 ELF/ar/共享库（仅 `linux/scripts/build.sh` 可执行），见 §3.5、§6 |
| GUI 截图（R4/R6） | 8 张截图经 t14 代理逐张目检（非人工验收）、t16 复核 SHA-256 未变：安装器 4 张 940×760、控制中心 4 张 1000×780；R4 新图已体现勾选/未勾选状态；t18 独立复审复核 8 图哈希与尺寸未变，见 §3.5、§7 |

## 2. 环境与夹具

- 系统：Deepin 25，内核 `6.6.159-amd64-desktop-hwe`，`x86_64`；Qt 6.8.0、DTK 6.7.52、glibc 2.38。
- 宿主系统文件（只读参考）：真实 Rime 共享数据位于 `/run/host/rootfs/usr/share/rime-data`（`default.yaml` 存在）；真实 `rime_deployer` 位于 `/run/host/rootfs/usr/bin/rime_deployer`，`fcitx5-remote` 位于 `/run/host/rootfs/usr/bin/fcitx5-remote`。沙箱内通过 `T9_SYSROOT=/run/host/rootfs` 映射；t14 验证期间宿主无运行中的 fcitx5/onboard 进程，t16 复验时 `pgrep -x fcitx5` 为空且未连接宿主会话总线。
- 安装前缀：t16 使用 `.tmp/repair2-prefix`，由当时干净构建 `.tmp/repair2-build` 执行 `cmake --install .tmp/repair2-build --prefix .tmp/repair2-prefix` 得到；包含 `bin/t9-installer`、`bin/t9-settings`、`include/t9linux`、`lib/libt9linux.a`、CMake 包文件、`share/t9linux/scheme` 与 `share/t9linux/onboard`。t17 清空并重建 `.tmp/repair2-build` 复测构建/CTest，未重装该前缀；仅注释措辞变化，行为不变。t14 的 `.tmp/repair-prefix` 保留仅作历史记录。
- 隔离根：`$ROOT=.tmp/repair-e2e`（t14 E2E），全部用户路径重定向到 `$ROOT`（`env.sh`）：
  - `HOME=$ROOT/home`，`XDG_CONFIG_HOME=$ROOT/config`，`XDG_DATA_HOME=$ROOT/data`，`XDG_STATE_HOME=$ROOT/state`，`XDG_CACHE_HOME=$ROOT/cache`，`XDG_RUNTIME_DIR=$ROOT/runtime`（0700），`T9_SYSROOT=/run/host/rootfs`。
  - `unset DBUS_SESSION_BUS_ADDRESS DISPLAY WAYLAND_DISPLAY`，E2E 命令经 `dbus-run-session --` 启动私有会话总线，不接触宿主会话。
  - `$ROOT/bin` 前置 `PATH`：`rime_deployer`、`fcitx5-remote` 是仅存在于 `.tmp/` 的加载器 shim（`exec .tmp/toolchain/bin/t9-run /run/host/rootfs/usr/bin/<name> "$@"`），**不是交付物**；真实安装环境按 `PATH` 调用系统二进制。
- t16 隔离根：`.tmp/repair2-run`（前缀检查 `.tmp/repair2-run/prefix`、自检 `.tmp/repair2-run/selftest`、无总线复跑 `.tmp/repair2-run/nobus`）。t16 不在这些步骤中运行 `dbus-run-session`，不设置 `DBUS_SESSION_BUS_ADDRESS`；前缀检查与无总线复跑显式 `env -u DBUS_SESSION_BUS_ADDRESS -u DISPLAY -u WAYLAND_DISPLAY`，并前置 `.tmp/repair-r5/bin` 夹具以调用宿主工具 shim。
- 夹具（原件保存在 `$ROOT/original/`）：
  - `$ROOT/data/fcitx5/rime/default.custom.yaml`：注释“用户既有配置：保留”、`patch.menu/page_size: 7`、`patch.schema_list/+: [luna_pinyin_simp]`、`patch.switcher/hotkeys: [F4]`。
  - `$ROOT/config/fcitx5/profile`：`DefaultIM=pinyin`，含 `keyboard-us` 与 `pinyin` 两项。
- 其他夹具：`.tmp/repair2-run/nobus`（t16 无会话总线/无 fcitx5 进程场景，配置原件复制自 `.tmp/repair-r5/original/`）、`.tmp/repair-r5`（t14 无总线夹具原件与日志）、`.tmp/repair-rollback`（预置无效 `schema_list: [double_pinyin]` 的失败回滚场景）、`.tmp/repair-run`（t14 前缀 `--check` 与自检历史记录）。均位于 `.tmp/`。

## 3. 构建、测试与文档一致性

### 3.1 干净统一构建与全量 CTest

```bash
LD_LIBRARY_PATH="$PWD/.tmp/toolchain/lib" \
T9_CMAKE="$PWD/.tmp/toolchain/bin/t9-host-cmake" \
T9_CTEST="$PWD/.tmp/toolchain/bin/t9-ctest" \
T9_CMAKE_ARGS_FILE="$PWD/.tmp/toolchain/t9-cmake-args.txt" \
linux/scripts/build.sh --build-dir .tmp/repair2-build > .tmp/repair2-build.log 2>&1
echo $?   # 0；日志末段：100% tests passed, 0 tests failed out of 16；Total Test time (real) = 49.43 sec
```

| # | 测试 | 检查数 | 结果 | 覆盖 |
| --- | --- | --- | --- | --- |
| 1 | `tst_xdg_paths` | 61 | PASS | XDG/HOME 路径与 fcitx4/fcitx5 用户目录抽象 |
| 2 | `tst_executables_process` | 87 | PASS | 可执行文件发现、进程环境、输出与退出码 |
| 3 | `tst_fcitx_profile` | 112 | PASS | profile 解析/合并（fcitx5、fcitx4 兼容格式） |
| 4 | `tst_rime_patch` | 118 | PASS | `default.custom.yaml` 安全合并与保留用户配置 |
| 5 | `tst_transaction` | 166 | PASS | 事务备份、原子写入、回滚与恢复 |
| 6 | `tst_environment` | 93 | PASS | 环境探测（框架、librime、rime_deployer、onboard、pkexec） |
| 7 | `tst_fcitx_controller` | 140 | PASS | fcitx5 运行状态判定（输出/总线/进程证据）、重载前确认、输入法切换命令、空段/空键值分隔符（R8） |
| 8 | `tst_onboard_adapter` | 58 | PASS | Onboard 布局发现/安装/启动命令（不自动启动） |
| 9 | `tst_rime_deployer` | 117 | PASS | `rime_deployer --build` 命令构造与执行适配 |
| 10 | `tst_dependency_installer` | 44 | PASS | 缺失依赖建议、`pkexec` 安装命令构造（不自动执行） |
| 11 | `tst_install_service` | 240 | PASS | 安装/卸载事务流程、失败回滚、重载二次确认 |
| 12 | `tst_settings_core` | 182 | PASS | 设置 6 项读写/校验/恢复、离线 21 与在线 23 诊断计数、修复动作、命令构造 |
| 13 | `tst_settings_ui` | 181 | PASS | 四页渲染、按钮状态、T9 复选框像素断言与截图（181 checks 含 R4 回归） |
| 14 | `tst_installer_core` | 300 | PASS | 安装器核心：解析、诊断、安装/卸载/回滚/探针与依赖命令 |
| 15 | `tst_installer_offscreen` | 70 | PASS | 安装器离屏进程、四页截图、自检与隔离安装 |
| 16 | `tst_install_tree` | 69 | PASS | `cmake --install` 安装树、树外运行、方案/资源发现与设置截图 |

合计 **2038** 个检查项（逐项之和）：R7 清理前曾误记总数为 2043；R8 前 16 项实测合计 2029，R8 为 `tst_fcitx_controller` 新增 3 组空段/空键值场景后该测试由 131 增至 140（+9），合计 2038；t17 清空构建目录重建后重跑仍为 2038（耗时 49.43 s，逐项数字不变）。t18 独立复审在 `.tmp/t18-build` 干净重建后 CTest 16/16、46.55 s，自解析 `.tmp/t18-build/Testing/Temporary/LastTest.log` 16 项 checks 合计同为 2038（`.tmp/t18-logs/ctest.log`）。当前检查数以 `.tmp/t18-build/Testing/Temporary/LastTest.log`（t16/t17 对应 `.tmp/repair2-build/Testing/Temporary/LastTest.log`）为准；历史总数 2043 仅作历史注记保留（§0 R7 行、README 与本段），不再作为当前统计值。

### 3.2 安装前缀隔离（R1，t16 复验）

- `cmake --install .tmp/repair2-build --prefix .tmp/repair2-prefix` 退出码 0（`.tmp/repair2-run/logs/install-prefix.log`），共 **45 个文件**：
  - `bin/`：`t9-installer`、`t9-settings`（2）
  - `include/t9linux/`：14 个公共头
  - `lib/`：`libt9linux.a`（1）
  - `lib/cmake/t9linux/`：4 个 CMake 包文件
  - `share/t9linux/onboard/`：`xiaobai-t9.onboard`、`xiaobai-t9.svg`（2）
  - `share/t9linux/scheme/`：22 个文件（`default.custom.yaml`、`README.md`、`manifest.json`、3 个 `xiaobai_simp.*.yaml`、3 个 Lua、13 个词典；`diff -rq scheme .tmp/repair2-prefix/share/t9linux/scheme` 无差异，见 `.tmp/repair2-run/logs/scheme-diff.txt`，退出码 0）
- 在源码树外以 `.tmp/repair2-run/prefix` 为隔离 HOME/XDG，使用 `T9_SYSROOT=/run/host/rootfs`、经 `.tmp/toolchain/bin/t9-run` 运行 `.tmp/repair2-prefix/bin/t9-installer --check --json`（`.tmp/repair2-run/logs/prefix-check.json`，stderr `.tmp/repair2-run/logs/prefix-check.err` 0 字节）：
  - `ready=true`；计数 `pass=10, warning=3, blocking=0, info=4`；`missingPackages=[]`；`scheme.fileCount=19`、`scheme.name=xiaobai_simp`、`scheme.version=2025.11.24-linux1`；
  - `resources.schemeDir=.tmp/repair2-prefix/share/t9linux/scheme`、`resources.resourcesDir=.tmp/repair2-prefix/share/t9linux/onboard` 且为首选候选，`schemeValid=true`、`onboardResourcesValid=true`；
  - 未创建事务目录（`installTransactions=[]`），未写入系统目录。
- t14 独立性复验（保留历史记录）：将源码 `scheme/` 与 `linux/resources/onboard/` 临时移出，重跑同一命令（`.tmp/repair-run/logs/prefix-check-nosource.json`）仍得到 `ready=true`、`scheme.fileCount=19`、`schemeValid=true`、`onboardResourcesValid=true`，选中的 `schemeDir`/`resourcesDir` 均为前缀。候选列表仍按搜索规则计算（包含源码树规则路径），但被选中的有效目录来自前缀。随后源码已移回并按 `.tmp/repair-run/logs/src-before.sha` 校验通过，`find scheme -type f` 恢复为 22 个文件；t16 未再移动源码树，安装副本与 `scheme/` 22 文件逐文件 diff 为空。
- 自动化测试 `tst_install_tree` 69 checks 在独立测试进程中重复验证安装树、树外 `--check --json` 发现 19 个负载与 Onboard 资源、无事务创建及设置 `--screenshot`；详见 `docs/installer.md`。

### 3.3 安装器离屏 GUI 自检

```bash
ROOT="$PWD/.tmp/repair2-run/selftest"
env -u DBUS_SESSION_BUS_ADDRESS -u DISPLAY -u WAYLAND_DISPLAY \
    HOME="$ROOT/home" XDG_CONFIG_HOME="$ROOT/config" XDG_DATA_HOME="$ROOT/data" \
    XDG_STATE_HOME="$ROOT/state" XDG_CACHE_HOME="$ROOT/cache" \
    XDG_RUNTIME_DIR="$ROOT/runtime" T9_SYSROOT=/run/host/rootfs \
    PATH="$PWD/.tmp/repair-r5/bin:$PATH" \
    QT_QPA_PLATFORM=offscreen \
    QT_QPA_PLATFORM_PLUGIN_PATH=/run/host/rootfs/usr/lib/x86_64-linux-gnu/qt6/plugins/platforms \
    QT_PLUGIN_PATH=/run/host/rootfs/usr/lib/x86_64-linux-gnu/qt6/plugins \
    .tmp/toolchain/bin/t9-run .tmp/repair2-prefix/bin/t9-installer --self-test
```

退出码 0，日志 `.tmp/repair2-run/logs/selftest.log`：窗口可见、尺寸 940×760、初始页签环境检查、诊断 17 项（通过 10、提醒 3、阻塞 0、信息 4）、安装按钮与阻塞状态一致、诊断文本包含环境检查内容、状态栏正确、选定 fcitx5、四页签切换正常、越界页签被拒绝，末尾输出“自检通过”。沙箱内经 `t9-run` 加载器运行离屏 Qt 时必须同时设置 `QT_QPA_PLATFORM=offscreen` 与插件路径（与 `.tmp/repair-e2e/env.sh` 一致），否则 Qt 报找不到平台插件并终止，这是加载器环境要求而非产品缺陷；真实系统安装无需这些设置。前缀二进制直接执行会因工具链 `libdtk6widget.so.6` 不在默认加载路径而退出 127，因此这里统一经 `t9-run` 调用。

### 3.4 R2/R3/R6/R7/R8 文档与代码一致性复核

- 文档环境变量名统一为 `T9_INSTALLER_SCHEME_DIR` / `T9_INSTALLER_RESOURCES_DIR`（与 `linux/installer/src/installer_core.cpp` 一致），旧变量名在 README、`docs/*.md` 中 0 命中。
- 尺寸：安装器默认与交付截图为 940×760、控制中心为 1000×780，与文档实测值一致（旧尺寸值已清除）。
- 计数：README、`docs/control-center.md`、`docs/tool-mapping.md` 与本报告中的诊断计数均已区分离线 21 项 / 在线 23 项；`tst_settings_core` 覆盖在线 23 项与离线 21 项断言（使用假 `fcitx5-remote` 与隔离环境，不触碰宿主）。
- 截图声明：旧的不实核对/生成来源措辞已清除，统一为“t14 代理逐张目检，非人工验收；R4 由独立审查发现、gui-settings 修复并重生成 `settings-t9.png`”。
- R7/R8 统计与 API：README、`docs/{installer,control-center,tool-mapping,verification}.md` 当前回归统计为 t17 复验 49.43 s / 2038 checks 与 t18 独立复审 46.55 s / 2038 checks（均 16/16、`tst_fcitx_controller` 140 checks）；安装前缀 `.tmp/repair2-prefix` 与 `.tmp/t18-prefix` 各 45 文件（t16 首轮 71.56 s 归档于 `.tmp/repair2-run/logs/t16-build.log`，仅作历史；t18 证据位于 `.tmp/t18-logs/`、`.tmp/t18-run/logs/`、`.tmp/t18-rollback/logs/`）；过期总数与旧构建目录不再作为当前回归依据（历史 2043 仅作整改注记保留于 §0 R7、README 与 §3.1；t14 E2E 与旧构建路径仅在标注为历史处保留）。`linux/` 中无 `Qt::SkipEmptyParts` 或 `Qt::KeepEmptyParts` 字面量/API 调用（仅 `linux/src/fcitx_controller.cpp:122` 1 行兼容性注释说明避免使用这些 Qt 5.14+ 重载参数，不含 `Qt::` 前缀）；`FcitxController::sessionBusReachable` 使用默认单参数 `split(separator)` 后由 `splitSkipEmptyParts` 手动过滤空串，Qt5 5.12 最低版本声明保持不变（`linux/CMakeLists.txt:93`、`linux/cmake/t9linuxConfig.cmake.in:8`）。

### 3.5 t18 二次独立复审（verdict=pass，t9 审计闭环）

依据 `.tmp/t18-logs/{configure,build,ctest}.log`、`.tmp/t18-run/logs/`、`.tmp/t18-rollback/logs/` 与 `.tmp/t18-build/Testing/Temporary/LastTest.log`（逐项复核）：

- 构建与测试：干净构建 `.tmp/t18-build` 重新 configure/build；CTest **16/16 通过**（`.tmp/t18-logs/ctest.log:36`，`Total Test time (real) = 46.55 sec`）；自解析 `LastTest.log` 16 个 PASS 项逐项 checks 为 61/87/112/118/166/93/140/58/117/44/240/182/181/300/70/69，合计 **2038**（与文档当前统计一致，2043 仅作历史注记）。
- 安装前缀隔离（R1）：`cmake --install .tmp/t18-build --prefix .tmp/t18-prefix` 共 45 文件（scheme 22、onboard 2）；方案与 Onboard 资源副本 `diff -rq` 0 差异；源码树外隔离 XDG 执行 `--check --json`：`ready=true`、`counts={pass:11,warning:2,blocking:0,info:4}`、`missingPackages=[]`、`scheme.fileCount=19`、`scheme.name=xiaobai_simp`、`scheme.version=2025.11.24-linux1`、`schemeValid=true`、`onboardResourcesValid=true`、`schemeDir=.tmp/t18-prefix/share/t9linux/scheme`、`resourcesDir=.tmp/t18-prefix/share/t9linux/onboard`（`.tmp/t18-run/logs/check-final.json`）。
- 隔离 E2E（无会话总线/无 fcitx5 运行）：`--install --yes --json` 退出码 0（`.tmp/t18-run/logs/install.json`）：事务 `20261221-171341-fb15c675`、`deployed=true`、`rolledBack=false`、`reloaded=false`、`writtenPaths` 23 项；告警含“fcitx 未在运行，已跳过重载”及 11 条非致命 Encode failure；未误报重载。
- 真实部署器探针（`.tmp/t18-run/logs/probe.out`）：选择方案 `xiaobai_simp` 后按键 `KP_6`、`KP_4`，`preedit=[64] cursor=2`，输出 5 个候选（你/呢/日/米/兒）；t18 复审记录仅要求 `preedit=[64]`，候选项数量与 t14 的 7 个不同不影响方案生效判定。
- 卸载恢复与失败回滚：`--uninstall --yes --json` 退出码 0（`.tmp/t18-run/logs/uninstall.json`），`restoredPaths=23`，用户 `default.custom.yaml` 与 `profile` 逐字节恢复；失败注入 `.tmp/t18-rollback/logs/install-force.json`：`deployed=false`、`rolledBack=true`、`writtenPaths=[]`，事务 manifest `rolled_back`，`before.sha` 所列原 3 文件 SHA-256 一致。
- 宿主与交付物不变量：t18 复核 6 路径快照 `host-before.txt`/`host-after-final.txt` 均 18036 B、`host-final.diff` 0 B；`/run/host/rootfs/usr/share/rime-data/default.yaml` SHA-256 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`、size=1365、mtime=1650618463、ctime=1796785054、inode=45485625、mode=644 与 t14/t16 一致；8 张 `docs/images/*.png` SHA-256/尺寸不变；t18 交付集 109 文件无 ELF/ar/共享库（仅 `linux/scripts/build.sh` 可执行）。
- 自检：`.tmp/t18-run/logs/selftest2.out` 窗口 940×760、诊断 17 项、选定 fcitx5、阻塞 0、末尾“自检通过”。
- 审核边界：t18 未在真实运行 fcitx5 桌面上重载/切换，未实际构建 Qt5/DTK5，未运行 Onboard 实机弹窗或在线真实诊断；未验证项完整保留于 §8。

### 3.6 Onboard T9 布局结构测试与隔离加载（t5）

- 结构测试 `tst_onboard_layout`（620 checks，PASS）：`linux/tests/tst_onboard_layout.cpp` 解析 `linux/resources/onboard/xiaobai-t9.onboard` 与 `xiaobai-t9.svg`，核对 XML 可解析、22 个键与 SVG 几何一一对应且不越界/不重叠、数字顺序 `7 8 9 / 4 5 6 / 1 2 3`、`0` 横跨三列、左列标点顺序 `， 。 ？ ！`、方向键十字布局（`←`/`→` 同排、`↑` 在 `↓` 正上方，并以 `rSub.y < rAdd.y`、`rDiv.x < rMul.x` 断言防反转）、`settings`/`hide` 复用 `key_defs.xml` 模板且不带 `char`/`keysym`/`label` 属性、导航键 keysym 与 label/tooltip 映射；构建与运行记录见 `.tmp/t5-build.log`、`.tmp/t5-test-tmp`，运行输出 `PASS tst_onboard_layout (620 checks)`。
- 隔离 XDG 加载（Onboard 自身 `LayoutLoaderSVG`）：`.tmp/t5-isolated/verify_loader.py` 在 `env -i` 隔离的 HOME/`XDG_*`（全部位于 `.tmp/t5-isolated/`）下，以只读 `INSTALL_DIR=/run/host/rootfs/usr/share/onboard` 加载 `$XDG_DATA_HOME/onboard/layouts/` 中的布局，输出 `.tmp/t5-isolated/loader.log`：`Onboard-Loader: OK (xiaobai-t9, 22 keys, 22 SVG geometries matched)`。22 键均获得 SVG 几何（Onboard 会忽略无几何的键，数量相等即全部匹配）；`settings`/`hide` 为 `BUTTON_TYPE(7)`、`code=settings/hide`、`image=preferences.svg/close.svg`，`config.get_image_filename` 解析到存在的系统图标；数字 `KP_7..9`/`KP_4..6`/`KP_1..3`/`KP_0`、方向键 `KP_Divide`/`KP_Multiply`/`KP_Subtract`/`KP_Add`、`KP_Decimal`、`KP_Enter` 与标点 `char` 均按预期加载。加载只读取只读根文件系统资源，未创建窗口、未触碰宿主配置；`DISPLAY=:0` 仅用于 `Gdk.init_check` 初始化。
- 边界：未在真实 X11/Wayland 会话渲染 Onboard 弹窗、未人工点击验证按钮与输入效果；待用户真实桌面验收（§8 保留说明）。

## 4. 隔离端到端验证（t14 记录；t16 复跑 §4.6；t18 独立复审见 §3.5）

§4.1–§4.5 为 t14 在 `.tmp/repair-e2e` 的实测记录，t16 未重复完整 E2E；R7/R8 未改动安装/卸载/回滚流程（R8 仅调整会话总线地址字符串的空段过滤并补充单测）。t16 在无会话总线夹具中复跑了 `--check` 与 `--install`（§4.6）；t18 独立复审在 `.tmp/t18-run` 重新执行无总线路径的安装/探针/卸载，并在 `.tmp/t18-rollback` 验证失败回滚（汇总见 §3.5），未重复 t14 的 dbus 完整流程。统一调用方式（在项目根执行 `source .tmp/repair-e2e/env.sh` 后，使用 t14 安装前缀二进制）：

```bash
dbus-run-session -- .tmp/repair-prefix/bin/t9-installer <模式> --json
```

### 4.1 安装前环境检查

`--check --json` 退出码 0（`.tmp/repair-e2e/logs/check.json`）：

- `ready=true`；计数 `pass=11, warning=2, blocking=0, info=4`；`missingPackages=[]`。
- 方案自动定位前缀 `share/t9linux/scheme`（`xiaobai_simp`、`2025.11.24-linux1`、19 个安装负载）；Onboard 资源定位前缀 `share/t9linux/onboard`。
- 提醒项：fcitx5 已安装并具备 Rime 插件但守护进程未运行（安装时将跳过重载）；方案尚未启用（安装时通过 `default.custom.yaml` patch 启用）。
- 未传 `--scheme-dir`/`--resources-dir`，验证的是自动发现路径。

### 4.2 事务安装

`--install --yes --json` 退出码 0（`.tmp/repair-e2e/logs/install.json`）：

| 字段 | 值 |
| --- | --- |
| `ok` / `deployed` / `rolledBack` / `reloaded` | `true` / `true` / `false` / `false` |
| `framework` | `fcitx5` |
| `transactionId` | `20261221-143122-f35fb00e` |
| `writtenPaths` | 23 项：19 个方案负载 + 2 个 Onboard 布局 + 合并后的 `default.custom.yaml` + fcitx5 `profile`（均在 `$ROOT` 内） |

- 告警：`清单列出的 default.custom.yaml 已跳过：由安装器通过 custom patch 合并处理`；`Encode failure × 11 条（非致命：个别词条编码失败已跳过）`；`fcitx 未在运行，已跳过重载`。
- 合并后的 `default.custom.yaml`（`.tmp/repair-e2e/logs/after-install-default.custom.yaml`）保留原注释、其他键与顺序，仅追加方案：

  ```yaml
  # 用户既有配置：保留
  patch:
    menu/page_size: 7
    schema_list/+:
      - schema: luna_pinyin_simp
      - schema: xiaobai_simp
    switcher/hotkeys:
      - F4
  ```

- `profile`（`.tmp/repair-e2e/logs/after-install-profile`）保留原 `keyboard-us`、`pinyin` 项与顺序，追加 `[Groups/0/Items/2] Name=rime` 并将 `DefaultIM` 设为 `rime`。
- 安装后 `--check --json` 退出码 0（`check-after-install.json`）：`ready=true`，通过 12、提醒 1（仅守护进程未运行）、阻塞 0、信息 4；`scheme-enabled` 通过；`installTransactions` 显示 1 个已提交事务。

### 4.3 真实 Rime 部署与探针

真实 `rime_deployer --build` 成功，部署产物位于 `$ROOT/data/fcitx5/rime/build/`：`xiaobai_simp.prism.bin` 264464 字节、`xiaobai_simp.reverse.bin` 292912 字节、`xiaobai_simp.schema.yaml` 9131 字节、`xiaobai_simp.table.bin` 43873444 字节。

`.tmp/probe/rime_probe`（`.tmp/` 下临时探针，调用 librime API，不属于交付物）以隔离用户目录与共享数据目录运行，对部署后的方案在 Rime 进程内调用 `process_key` 传入 X11 keysym `0xffb6`（`KP_6`）、`0xffb4`（`KP_4`）（不经过操作系统输入栈，不模拟或注入系统键盘事件）；输出（`.tmp/repair-e2e/logs/probe-t9.out`）：

```text
select_schema(xiaobai_simp)=1
current_schema=xiaobai_simp
process_key(0xffb6)=1
process_key(0xffb4)=1
preedit=[64] cursor=2
cands(7) pageno=0:
  0: 你	[ni]
  1: 呢	[ni]
  2: 日	[mi]
  3: 米	[mi]
  4: 兒	[ni]
  5: 迷	[mi]
  6: 擬	[ni]
```

这验证了“方案安装 + 用户 custom patch 启用 + 真实部署 + Rime 将 `KP_6`/`KP_4` 作为九宫格数字键处理”的完整链路。

### 4.4 卸载与恢复

`--uninstall --yes --transaction 20261221-143122-f35fb00e --json` 退出码 0（`.tmp/repair-e2e/logs/uninstall.json`）：

- `ok=true`、`restoredPaths` 23 项、`redeployed=true`、`reloaded=false`；告警 `fcitx 未在运行，已跳过重载`。
- 用户原有 `default.custom.yaml` 与 `profile` 与原夹具逐字节一致（`cmp` 通过）。
- 19 个方案文件与 2 个 Onboard 用户布局文件全部移除，Onboard 布局目录不存在。
- 卸载后 `--check --json` 退出码 0（`check-after-uninstall.json`）：`ready=true`，通过 11、提醒 2（守护进程未运行、方案未启用）、阻塞 0、信息 4；`installTransactions` 为空。
- 保留的 Rime 运行期产物（非安装事务写入，符合设计）：`$ROOT/data/fcitx5/rime/{build/,luna_pinyin.userdb/,xiaobai_simp.userdb/,user.yaml}`；文档已说明部署器构建目录可能残留，用户可手动清理。

### 4.5 失败回滚（真实部署器失败）

在独立夹具 `.tmp/repair-rollback` 预置用户 `default.custom.yaml` 含无效 `schema_list: [double_pinyin]`（共享数据中不存在该方案），执行 `--install --yes --json`：

- 退出码 1（`.tmp/repair-rollback/logs/install.json`）：`ok=false`、`deployed=false`、`rolledBack=true`、`writtenPaths=[]`、`reloaded=false`。
- 错误：`Rime 部署失败：rime_deployer 部署失败（退出码 1）：E... missing input schema: double_pinyin ...`；告警 2 条：`清单列出的 default.custom.yaml 已跳过：由安装器通过 custom patch 合并处理`、`注意：rime_deployer 可能已在 .../rime/build 生成构建产物，回滚不会删除该目录`。
- 回滚后原配置恢复：`default.custom.yaml` 与 `profile` 的 SHA-256 与回滚前原件一致（`.tmp/repair-rollback/logs/before-sha.txt`）；方案与 Onboard 文件不存在；事务目录 `$ROOT/state/t9linux/transactions/20261221-143351-272cabb2/manifest.json` 留作审计。
- 残留的 `rime/build/`、`default.custom.yaml`、`user.yaml` 均位于隔离 `$HOME/XDG` 内，未触碰宿主。

### 4.6 无会话总线 / 无 fcitx5 进程路径（R5）

t16 在独立夹具 `.tmp/repair2-run/nobus`（隔离 HOME/XDG；原件复制自 `.tmp/repair-r5/original/{default.custom.yaml,profile}`；不经 `dbus-run-session`，显式 `env -u DBUS_SESSION_BUS_ADDRESS -u DISPLAY -u WAYLAND_DISPLAY`；验证时 `pgrep -x fcitx5` 为空），经 `.tmp/toolchain/bin/t9-run` 调用 `.tmp/repair2-prefix/bin/t9-installer`：

- `--check --json` 退出码 0（`.tmp/repair2-run/logs/nobus-check.json`）：`ready=true`，`counts={pass:11, warning:2, info:4, blocking:0}`，`missingPackages=[]`；框架项为提醒“已安装并具备 Rime 插件……但守护进程未运行；安装时将跳过重载输入法”；`scheme.fileCount=19`。
- `--install --yes --json` 退出码 0（`.tmp/repair2-run/logs/nobus-install.json`）：事务 `20261221-161740-ab6a5bbb`，`ok=true`、`deployed=true`、`rolledBack=false`、`reloaded=false`、`writtenPaths` 23 项；告警 3 条：`清单列出的 default.custom.yaml 已跳过：由安装器通过 custom patch 合并处理`、`Encode failure × 11 条（非致命：个别词条编码失败已跳过）`、`fcitx 未在运行，已跳过重载`；没有误报 fcitx 运行中或 `reloaded=true`。
- 合并结果：`default.custom.yaml` 保留原注释、`menu/page_size: 7` 与 `F4` 热键，并在 `schema_list/+` 追加 `xiaobai_simp`；`profile` 的 `DefaultIM` 改为 `rime`，保留原 `keyboard-us`、`pinyin` 并追加 `[Groups/0/Items/2] Name=rime`。
- 单元测试 `tst_fcitx_controller`（140 checks，含 R8 空段/空键值用例）、`tst_install_service`（240 checks）、`tst_environment`（93 checks）覆盖：`fcitx5-remote --check` 退出 0 但 stdout `1` 且无总线/进程证据时不判运行；stdout 空/`0`/`2` 需总线或进程证据；退出非 0 不运行；`DBUS_SESSION_BUS_ADDRESS` 中空段/空键值会被跳过；`reload` 内部及服务层二次确认；fcitx4 分支保持兼容设计且文档声明未真机验证。
- t14 同场景记录保留为历史：`.tmp/repair-r5/logs/{check-nobus,install-nobus}.json`，事务 `20261221-143516-0b437a26`。

## 5. 宿主不变性校验

- 快照脚本 `.tmp/repair-e2e/snapshot.sh` 只读遍历 6 个路径（`~/.config/fcitx5`、`~/.local/share/fcitx5`、`/run/host/rootfs/usr/share/rime-data`、`/run/host/rootfs/usr/share/onboard`、`~/.config/onboard`、`~/.local/share/onboard`），记录类型/权限/mtime/大小/inode/符号链接目标及 `default.yaml` SHA-256；后两路径不存在时记 `MISSING`。
- 安装前 `.tmp/repair-e2e/logs/host-before.txt` 与全流程（安装、部署、探针、卸载）后 `host-after.txt` 均 **251 行**，`LC_ALL=C sort` 后 `diff` 为空（`host-diff.txt` 为 0 字节）。
- 共享 `default.yaml` 前后一致：SHA-256 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382`，`size=1365`、`mtime=1650618463`、`ctime=1796785054`、`inode=45485625`、`mode=644`。
- t16 只读复核：共享 `default.yaml` 的 SHA-256 `dd55653a991f9418eb425ee2112666f82e3e753c5ce3ed5702dd243041a45382` 与 `size=1365`、`mtime=1650618463`、`ctime=1796785054`、`inode=45485625`、`mode=644` 均与 t14 记录一致；`docs/images/` 8 张截图 SHA-256 与 §7 表一致。t16 的写入仅发生在 `.tmp/repair2-build`、`.tmp/repair2-prefix`、`.tmp/repair2-run` 与 `.tmp/repair2-build.log`。
- t18 独立复审只读复核：`.tmp/t18-run/logs/host-before.txt` 与 `host-after-final.txt` 均 **18036 字节**，`host-final.diff` 为 0 字节；共享 `default.yaml` SHA-256 与 `size=1365`、`mtime=1650618463`、`ctime=1796785054`、`inode=45485625`、`mode=644` 未变，8 张 `docs/images/*.png` SHA-256 未变；写入仅发生于 `.tmp/t18-build`、`.tmp/t18-prefix`、`.tmp/t18-run`、`.tmp/t18-rollback` 与 `.tmp/t18-logs`。
- 宿主 `~/.config/onboard`、`~/.local/share/onboard` 前后均为 `MISSING`；全部写入仅发生在 `.tmp/` 隔离目录内（`writtenPaths` 23 项均在 `$ROOT` 内）。
- t14 源码树在 R1“移开源码目录”复验后已恢复：`sha256sum -c .tmp/repair-run/logs/src-before.sha` 三文件 OK，`scheme/` 22 个文件，`linux/resources/onboard/` 2 个文件；t16 未再移动源码树，安装副本与 `scheme/` 无差异。

## 6. 安全合规静态扫描

最终扫描记录：`.tmp/repair2-run/logs/safety-scan-final.txt`（2026-12-22 00:20，126 行；覆盖 `linux/`（排除 `build*`）、`scheme/`、测试夹具与脚本；t16 干净构建源码）。t14 扫描记录 `.tmp/repair-run/logs/safety-scan-final.txt`（2026-12-21 22:57，122 行）保留为历史。模式包含 `evdev`、`uinput`、`/dev/input`、`XRecord`、`XGrabKey`、`XTest`、`xdotool`、`ydotool`、`wtype`、`keyd`、`kanata`、`interception`、`hwdb`、`setxkbmap`、`xmodmap`、`libinput`、`WH_KEYBOARD_LL`、`WH_MOUSE_LL`、全局键盘钩子、键盘钩子、按键注入/合成/模拟输入等。t18 独立复审另以同口径确认：禁止实现 0 命中、交付集 109 文件无 ELF/ar/共享库（仅 `linux/scripts/build.sh` 可执行），4 处否定性文本与词条“挂一钩子”维持不变。

- **实现/配置/脚本**：无任何全局键盘钩子、事件拦截、重写、合成或模拟按键实现；无 `/dev/input`、`/dev/uinput`、`/dev/hidraw` 读取；无禁止工具名引用。仓库唯一脚本是 `linux/scripts/build.sh`；源码中 `/dev/` 仅出现于 build.sh 的 `2>/dev/null`。
- **代码命中仅 4 处否定性文本**：
  - `linux/settings/src/settings_service.h:61`：注释“不直接修改系统配置，也不向运行中的 Onboard 注入按键或事件。”
  - `linux/settings/src/pages.cpp:1065`：界面说明“Rime key_binder（KP_* 键）+ Onboard 布局；不做硬件改键或按键注入”。
  - `linux/settings/tests/tst_settings_ui.cpp:396`：提示文本“启动 Onboard（只通过 onboard 可执行文件 + 用户布局，不合成按键）。”
  - `linux/settings/tests/tst_settings_ui.cpp:402`：注释“切换输入法：经 fcitx5-remote -s rime（不注入按键）。”
- **方案数据**：`scheme/dicts/sogou_chengyusuyu.dict.yaml` 词条“挂一钩子”为自然语言词条，与键盘钩子无关。
- **文档**：`docs/` 中相关词汇均出现在安全约束（禁止……）、上游 Windows 行为审计或“不迁移”说明中，不含实现步骤或指令。
- **进程执行边界**：安装/设置仅构造并执行用户级工具（`rime_deployer`、`fcitx5-remote`/`fcitx-remote`、`onboard`、`gsettings`），`QProcess::startDetached` 仅用于启动用户显式点击的 `onboard` 与控制中心；`DependencyInstaller` 仅返回 `pkexec` + 包管理器命令字符串，须 GUI 确认后才可能执行。本任务未执行 `--install-deps`/`pkexec`，未安装系统包；未切换 NumLock/CapsLock；未自动启动或操作 Onboard。
- **测试夹具**：测试中的假命令仅限允许的用户级工具（`fcitx5`/`fcitx5-remote`/`rime_deployer`/`onboard`/`gsettings`/`pkexec`/包管理器），测试与集成验证未使用 xdotool 等模拟输入工具。

## 7. GUI 截图索引

交付截图位于 `docs/images/`（8 张）。生成来源：安装器 4 张与 `settings-status/diagnose/about` 来自 `.tmp/t7-e2e/screenshots/`（2026-12-21 18:12）；`settings-t9.png` 来自 `.tmp/gui-smoke/screenshots/t9.png`（19:38，R4 整改后由 gui-settings 重新生成）。t14 逐张读取文件目检（**代理目检，非人工验收**）并实测尺寸/哈希；t16 复核 8 张图的 SHA-256 与下表完全一致，t14/t16 均未修改界面代码；t18 复核 8 张交付图 SHA-256 与尺寸均未变，未修改交付截图。安装器/控制中心离屏截图在隔离 XDG、`offscreen`、私有 D-Bus 会话下生成，控制中心 `--screenshot` 为离线只读模式。

| 截图 | 尺寸 / 字节 / sha256 前 12 位 | 内容 |
| --- | --- | --- |
| `installer-page0-check.png` | 940×760 / 201287 / `39f5a9d3c848` | 环境检查页：17 项（通过 12、提醒 1、阻塞 0、信息 4），fcitx5、共享数据、方案已启用、Onboard、选定框架与路径 |
| `installer-page1-options.png` | 940×760 / 169748 / `898fdb8e7ba8` | 安装选项页：6 个动作复选框、框架/方案/资源路径、覆盖安装选项、目标路径说明 |
| `installer-page2-rollback.png` | 940×760 / 92946 / `a8e36e23949b` | 卸载/回滚页：事务列表显示 `20261221-100930-39866ee5`（23 路径） |
| `installer-page3-diagnostics.png` | 940×760 / 213058 / `a649c1caff52` | 诊断与日志页：检查清单文本与复制按钮 |
| `settings-status.png` | 1000×780 / 117538 / `5e09bb3e0d38` | 状态概览：环境、T9 屏幕键盘布局已安装、离线模式说明与禁用写入按钮 |
| `settings-t9.png` | 1000×780 / 129648 / `51c45cb1c44a` | T9 设置（R4 整改后新图）：6 项设置，已选为蓝底白勾 + `已开启`，未选为空心框 + `已关闭`，禁用态页码/复选框清晰可辨 |
| `settings-diagnose.png` | 1000×780 / 163843 / `06b28b667b6c` | 诊断与修复（离线 21 项）：共 21 项检查：错误 0、警告 0、提示 3、正常 18；含所属分组与修复按钮 |
| `settings-about.png` | 1000×780 / 146360 / `ccb78f5c5d82` | 关于：首版边界、工具重构对照、用户/Onboard 路径与验证提示 |

完整 sha256：

```text
39f5a9d3c848ddc97a30a5211555368d443f67e7b329db0f77b4f178c2b17e4e  docs/images/installer-page0-check.png
898fdb8e7ba879d24bb8d625515a627f78af0d56614f96a7f3a13294068d143e  docs/images/installer-page1-options.png
a8e36e23949b42f62c7b0676c45114d5abaebd2d757b54bf2953682b0dea7e0b  docs/images/installer-page2-rollback.png
a649c1caff525401d5e77099eee3651e168bf66a872526f6d01b4b0cb12ac0b2  docs/images/installer-page3-diagnostics.png
5e09bb3e0d380850f53403cd0e4808da203555953afa2c84924a1822042830f2  docs/images/settings-status.png
51c45cb1c44ad856fefc44a4b262581487055b33fcb129ced13b6fb5e973a767  docs/images/settings-t9.png
06b28b667b6c338a44004c26b43d47f681c7f7492844d35f15949025601c1b13  docs/images/settings-diagnose.png
ccb78f5c5d82e3dff69760028e9461299ea180982bda0b775084b640414271d5  docs/images/settings-about.png
```

- R4 说明：t9 独立复审发现原 `settings-t9.png` 中已勾选状态不可见；gui-settings 在 t12 以自绘指示框（蓝底白勾/空心框）加状态文本（`已开启`/`已关闭`）修复并重新生成交付图。t14 读取新图确认已选/未选/禁用态均清晰可见；t16 干净构建的 `tst_settings_ui` 181 checks PASS，并生成 `.tmp/repair2-build/test-tmp/tst_settings_ui/screenshots/t9.png`（199974 字节，当前测试终态带滚动条）复现相同可见区分（t14 对应测试产物为 `.tmp/repair-build/.../t9.png`，199074 字节）。离线/禁用态与真实桌面渲染的差异见 §8。
- 在线诊断 23 项未出现在离线交付截图中：`settings-diagnose.png` 为离线 21 项（0 错误/0 警告/3 提示/18 正常）；在线 23 项由 `tst_settings_core` 断言与 t9 复审截图佐证，真实 fcitx5 运行中的在线界面未在桌面实测。

## 8. 未验证项与限制（t18 复审通过后仍保留）

- **fcitx5 真实运行态重载/切换未实测**：验证环境无运行中的 fcitx5/onboard 进程（t16 复核 `pgrep -x fcitx5` 为空），安装/卸载均报告“已跳过重载”（`reloaded=false`）；`fcitx5-remote -r` 的实际生效延迟、桌面输入框选词与 `fcitx5-remote -s rime` 切换未实测。
- **fcitx5 状态判定边界**：已在无总线/无进程与假 `fcitx5-remote` 输出分支下验证不误报（t14 R5 实测 skipped reload；t16 复跑同场景见 §4.6；单测 `tst_fcitx_controller` 140 checks）；有可用会话总线且 fcitx5 真实运行时的 `isRunning`/`reload` 行为仍待真实桌面验证，不宣称已实机通过。
- **旧工具链未验证**：Qt5/DTK5 构建、fcitx4 路径与重载、glibc 2.28 构建/运行均未验证；仅保留代码级兼容设计。R8 已将 `Qt::SkipEmptyParts`（Qt 5.14+）从 API 调用中移除（:122 仅保留说明性兼容注释；t17 去掉注释中的 `Qt::` 前缀后已无该枚举字面量命中）并改用 Qt 5.12 起可用的默认单参数 `split` 后手动跳过空项，但当前环境没有 Qt5/Qt 5.12/DTK5 工具链，未实际用 Qt5 编译或运行；`tst_fcitx_controller` 140 checks 是在 Qt 6.8.0 下通过的；t18 复审未实际用 Qt5 构建，未改变该边界。
- **Onboard 真实弹窗与持久化未验证**：已增加 `tst_onboard_layout`（620 checks）与 Onboard `LayoutLoaderSVG` 隔离加载（22 键/22 SVG 几何、`settings`/`hide` 按钮模板解析，见 §3.6）；真实图形会话打开 Onboard 后的渲染/尺寸/位置、按钮点击效果与用户 `gsettings` 默认布局持久化仍未经实机验证；布局文件安装/移除、发现与命令构造已由既有测试覆盖，启动仍由用户主动点击触发。
- **在线诊断真实场景**：离线 21 项与在线 23 项计数及界面渲染已通过单元测试/隔离假命令验证；真实桌面在线运行态（fcitx5 运行时）下的诊断查询与修复动作未实测。
- **部署编码警告**：真实 `rime_deployer` 报告 `Encode failure × 11 条`（错误日志含 `3D龙`、`3D龙II`、`3D龙Z`、`多边兽Ⅱ`、`谜拟Ｑ`、`卡璞・鸣鸣` 等词条），部署返回 0、探针出词正常；11 条编码失败词条未逐条审计，未擅自修改上游数据。
- **系统依赖安装未执行**：未运行 `--install-deps`/`pkexec`，未修改宿主包状态；“可选提权依赖安装”仅由命令构造与单元测试覆盖。
- **离屏渲染限制**：GUI 截图来自 Qt `offscreen` 平台，不等同于真实 X11/Wayland 合成器下的窗口特效、缩放与交互；真实桌面手工验收待用户进行。
- **沙箱路径差异**：本环境通过 `T9_SYSROOT=/run/host/rootfs` 与 `.tmp/` 加载器 shim 运行宿主 Rime 工具；真实 Deepin 25 系统路径分支由 `tst_install_tree` 与单元测试覆盖，但未在无沙箱的真实系统上重复 E2E。

## 9. 证据文件

- 干净构建与测试（t16/t17 历史延续）：`.tmp/repair2-build.log`、`.tmp/repair2-build/Testing/Temporary/LastTest.log`；干净构建目录 `.tmp/repair2-build`。
- t18 二次独立复审：`.tmp/t18-build`（干净构建）、`.tmp/t18-logs/{configure,build,ctest}.log`、`.tmp/t18-run/logs/{check-final.json,install.json,uninstall.json,probe.out,selftest2.out,host-before.txt,host-after-final.txt,host-final.diff}`、`.tmp/t18-prefix/`（45 文件）、`.tmp/t18-rollback/logs/{install-force.json,before.sha}` 与 `.tmp/t18-rollback/state/t9linux/transactions/20261221-171448-3ca61a3e/manifest.json`。
- 安装前缀：`.tmp/repair2-run/logs/install-prefix.log`、`.tmp/repair2-prefix/`（45 个文件、`scheme/` 副本、`onboard/`）；安装副本与 `scheme/` 对比 `.tmp/repair2-run/logs/scheme-diff.txt`；t14 源码恢复校验 `.tmp/repair-run/logs/src-before.sha`。
- 前缀运行/自检/扫描：`.tmp/repair2-run/logs/{prefix-check.json,prefix-check.err,selftest.log,safety-scan-final.txt}`；t14 历史记录 `.tmp/repair-run/logs/{prefix-check.json,prefix-check-nosource.json,selftest-final.log,safety-scan-final.txt}`。
- 隔离 E2E（t14 历史记录）：`.tmp/repair-e2e/logs/{check,install,check-after-install,uninstall,check-after-uninstall,probe-t9.out,host-before,host-after,host-diff,safety-scan}.{json,txt,out}`、`env.sh`、`snapshot.sh`、`original/`、`after-install-*`。
- 无总线/未运行路径：t16 `.tmp/repair2-run/logs/{nobus-check,nobus-install}.json`；t14 历史 `.tmp/repair-r5/logs/{check-nobus,install-nobus}.json`。
- 失败回滚：`.tmp/repair-rollback/logs/{install.json,before-sha.txt}`、`$ROOT/state/t9linux/transactions/20261221-143351-272cabb2/`、`original/`。
- Onboard T9 布局（t5）：结构测试构建 `.tmp/t5-build.log`、隔离 XDG 加载脚本与输出 `.tmp/t5-isolated/verify_loader.py`、`.tmp/t5-isolated/loader.log`；布局安装副本位于 `.tmp/t5-isolated/data/onboard/layouts/`。
- 截图：交付副本 `docs/images/*.png`（上表 8 张）；t16/t17 测试生成图 `.tmp/repair2-build/test-tmp/tst_settings_ui/screenshots/{status,t9,diagnose,about,offline-status}.png`（t17 重建后 `t9.png` 仍为 199974 字节）。
