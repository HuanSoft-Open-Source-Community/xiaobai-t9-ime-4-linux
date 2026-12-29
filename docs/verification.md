# 双平台验证记录

最近一次验证：2026-12-28。所有结论来自实际构建/运行，不使用历史审计快照。

## 环境

| 平台 | 地址/方式 | 工具链 | 说明 |
| --- | --- | --- | --- |
| Deepin 25 测试机 | 172.16.83.130（VMware `vmrun`） | Qt 6.8.0 / DTK 6.7.52 / fcitx5 / librime 1.17.0 | 测试机仅有运行时环境；在 Deepin 25 开发机制作安装树后部署到测试机真实桌面（`DISPLAY=:0`、`QT_QPA_PLATFORM=dxcb;xcb`）运行并截图 |
| Deepin 25 开发机 | 本机 | 同上 | 用于完整构建与 28 项 CTest |
| UOS 20 测试机 | 172.16.83.128（SSH） | Qt 5.11.3 / DTK 5.6.16 / fcitx4 / librime 1.4.0 | 在测试机内完成全量构建、CTest 与真实桌面截图 |

## 本轮界面与兼容性改动

1. 控制中心侧栏改为内缩圆角导航：图标运行时按调色板绘制，未选中项不绘制卡片背景，选中态与亮/暗主题一致。
2. 信息降噪：
   - 状态概览 9 行信息压缩为 6 行，路径/内核/插件放入提示；
   - T9 设置移除受管键清单、路径和逐行状态文字，模糊音 19 组收进折叠抽屉；
   - 皮肤页改为主题列表 + 预览双栏，图片组与颜色编辑收进折叠抽屉，颜色区两列排布，内部键名放入提示；
   - 诊断页使用状态图标 + “分组 · 标题”，详情面板精简；
   - 关于页移除大段范围说明与内部架构细节；
   - 安装器移除每页长说明，环境检查不铺长路径副标题，安装目标路径收起，按需保留诊断日志全文。
3. UOS / Qt 5.11 / DTK 5 兼容修复（真实 UOS 测试暴露）：
   - CMake Qt5 最低版本改为 5.11（UOS 为 5.11.3）；
   - 移除 `QByteArrayView`，替换 `Qt::SkipEmptyParts` 等 Qt 5.14+ 用法；测试兼容 Qt5 `QLabel::pixmap()` 指针接口；为测试链接 `Threads::Threads`；
   - CLI 错误输出改为直接写 UTF-8 字节，避免 `C.UTF-8` 下 Qt5 `QTextStream` 二次编码；
   - 随包图标优先加载 PNG，避免 DTK5 在离线截图时向 `XDG_CACHE_HOME/deepin/icons` 写入 SVG 缓存；
   - 单实例激活在既有实例快速关闭连接时按 `write()` 字节数判断送达，避免 `flush()` 竞态误判；
   - `SkinStore` 默认重载按传入环境解析会话总线；修正测试中的悬空指针与平台硬编码内核断言。
4. Deepin 25 真实桌面验证确认：标题栏、应用图标、侧栏图标、紧凑页面与安装器在 DXCB 下渲染正常；未加载 DXCB 的普通 `xcb` 环境保持嵌入模式，由窗口管理器提供系统标题栏。

## 自动化测试

- Deepin 25 开发机：`ctest --test-dir .tmp/build-deepin --output-on-failure` → **28/28 通过**（2026-12-28）。
- UOS 20 测试机：`ctest --test-dir .tmp/build-uos --output-on-failure` → **28/28 通过**（2026-12-28，显式传入会话总线 `DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus`）。
- Deepin 25 测试机（172.16.83.130）：
  - 安装树中 `t9-settings` 五个页面 `--screenshot` 全部成功生成 1000×780 PNG；
  - `t9-installer --self-test` 输出“自检通过”（窗口可见、标题栏内容、17 项诊断、6 个高级开关、四页切换、越界拒绝）；
  - `t9-installer` 四个页面 `--screenshot` 全部成功生成 940×760 PNG。
- UOS 20 测试机：真实桌面 `DISPLAY=:0` 下 `t9-settings` 五页与 `t9-installer` 四页 `--screenshot` 全部成功（UOS 截图保存在验证临时目录；仓库内 `docs/images/` 截图取自 Deepin 25 测试机真实桌面）。

## 证据文件

- 控制中心五页截图（Deepin 25 测试机 172.16.83.130 真实桌面）：`docs/images/settings-{status,t9,skin,diagnose,about}.png`
- 安装器四页截图：`docs/images/installer-page{0-check,1-options,2-rollback,3-diagnostics}.png`
- 双平台对比截图保存在本地验证临时目录（不随仓库提交）。

## 已知限制

- 未在真实桌面上逐键键入验证 Rime 候选出字与输入法切换；自动化覆盖了命令构造、隔离夹具与离屏交互。
- 控制中心与安装器的真实桌面点击写配置流程未做人工逐项验收；写入逻辑由隔离测试与核心库测试覆盖。
- Onboard 背景绘制、托盘宿主接管与 fcitx5 `ReloadAddonConfig` 实际视觉刷新仍依赖目标桌面环境；测试覆盖协议与状态机。
- Deepin 25 测试机未安装开发工具链，因此使用同版本开发机构建的安装树部署运行；UOS 20 测试机完成原生构建与测试。
