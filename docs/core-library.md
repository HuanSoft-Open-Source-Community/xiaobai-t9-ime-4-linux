# 公共核心库（libt9linux）

`libt9linux` 是共享库（`libt9linux.so`，SONAME `libt9linux.so.0`），为控制中心、安装器与 `t9-onboard` 提供与界面无关的公共能力。源码位于 `linux/src/`，公共头文件位于 `linux/include/t9linux/`。

## 模块

| 头文件 | 职责 |
| --- | --- |
| `t9linux/version.h` | 版本号与编译期 Qt/DTK 主版本定义 |
| `t9linux/app_identity.h` | 应用 ID、桌面入口/图标名、可执行文件名与显示名；图标优先加载随包 PNG 并回退主题/SVG |
| `t9linux/i18n.h` | 语言标签规范化、翻译目录解析与 `.qm` 安装 |
| `t9linux/xdg_paths.h` | HOME/XDG 路径解析、`T9_SYSROOT` 映射、框架对应用户目录与 profile 路径 |
| `t9linux/framework.h` | `FcitxFramework`（fcitx5/fcitx4）枚举与显示名 |
| `t9linux/environment.h` | 探测系统、Qt/DTK、librime/插件、fcitx 安装与运行态、Onboard、pkexec 与系统软件包安装器等 |
| `t9linux/process.h` | 命令构造、带超时的进程执行与按 PATH/sysroot 查找可执行文件 |
| `t9linux/rime_patch.h` | Rime custom patch 解析、合并与受管键生成；含 librime 版本相关绑定适配判据 |
| `t9linux/profile_merge.h` | fcitx5/fcitx4 用户 profile 合并，启用并选择 rime 输入法 |
| `t9linux/transaction.h` | `FileTransaction`：备份、临时文件原子替换、权限保留、提交/回滚/恢复事务 |
| `t9linux/rime_deployer.h` | 构造并执行 `rime_deployer --build <用户目录> <共享数据目录>` |
| `t9linux/fcitx_controller.h` | fcitx 运行状态查询、启动、重载、切换输入法、Rime 插件探测 |
| `t9linux/install_service.h` | 安装/升级/卸载事务编排、提交后部署与重载、结果汇总 |
| `t9linux/onboard_adapter.h` | Onboard 布局发现、启动命令（优先 `t9-onboard`）、D-Bus 显隐/切换、用户级 `gsettings` 命令 |
| `t9linux/rime_runtime.h` | 随包 fcitx4 Rime Lua 运行库校验、用户目录部署与状态记录 |
| `t9linux/dependency_installer.h` | 按发行版/Rime 共享方案生成依赖包建议与包名映射（UOS 20 / KOS V10 使用 librime-data 等命名）；普通环境 `pkexec` 安装命令；UOS `apt download` 到临时目录 + 系统软件包安装器批量安装 |
| `t9linux/window_platform.h`、`window_chrome.h`、`app_identity.h` | 标题栏/平台策略、DTK 标准关于对话框元信息、图标解析与桌面身份 |

## 接口与安全约定

- 所有写操作经 `XdgPaths` 限定在当前用户 XDG 目录；`FileTransaction` 拒绝受保护系统路径并保留原权限。
- 事务清单保存于 `$XDG_STATE_HOME/t9linux/transactions/<id>/`；跨进程部署/重载由 `$XDG_STATE_HOME/t9linux/deploy.lock` 的 `DeployMutex` 串行化。
- fcitx4 批次“应用设置 + 部署 + 重载”采用停止 → 等待退出 → `rime_deployer --build` → 重新启动的顺序，避免二次重建；单独重载仍走 `reload`。
- 不替换系统 Rime 引擎，不写 `/usr/share/rime-data`；不调用任何键盘事件注入/拦截接口。
- Rime Lua 运行库只面向 fcitx4 部署到用户 `$XDG_CONFIG_HOME/fcitx/lib`，并写入 `$XDG_DATA_HOME/t9linux/rime-lua/installed.json` 标记；fcitx5 环境跳过。

## 构建与测试

核心库测试位于 `linux/tests/`，覆盖路径解析、进程执行、rime patch、fcitx profile/controller、事务、环境探测、Onboard 适配与布局、Rime 部署与 Lua 运行库、依赖建议、安装服务、i18n、窗口平台与打包布局。测试通过 `T9_SYSROOT` 映射系统路径到夹具，仅写入 `T9_TEST_TMP`。

支持平台：
- Deepin 25：Qt 6.8 / DTK 6.7 / fcitx5 / librime 1.17。
- OpenKylin 2.0 SP2、Kylin OS V11：Qt 6 / DTK 6 工具链。
- UOS 20、KylinOS V10 SP1：Qt 5.11 / DTK 5.6 / fcitx4 / librime 1.4。
