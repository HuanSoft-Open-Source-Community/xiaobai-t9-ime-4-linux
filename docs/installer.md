# 一键部署安装器（t9-installer）

`t9-installer` 负责小白 T9 的安装生命周期：环境检查、安装/升级、卸载与回滚、诊断日志。安装完成后通过“打开控制中心”把日常设置与个性化交给 `t9-settings`。

## 界面

- 原生 DTK `DMainWindow`，默认 940×760，最小 900×640；标题栏经 `window_chrome::configureTitlebar` 统一配置，标题栏菜单包含“主题”子菜单（浅色/深色/跟随系统，默认跟随系统，可单独切换当前应用亮暗色）。
- 四个页签：环境检查、安装、卸载与回滚、诊断日志；顶部 `DTabBar`，底部状态栏右侧固定“打开控制中心”。
- **环境检查**：显示结论图标/文案、紧凑检查列表（左侧状态图标 + 标题，右侧“通过/提醒/阻塞/信息”，完整说明在提示与诊断日志）、简要分类计数、需处理项建议与操作按钮（安装缺失依赖…、重新检查、下一步）。
- **安装**：固定输入法框架选择、将执行步骤摘要与安装目标提示（完整路径在提示/日志中）；高级选项收进 `DDrawer`，包含方案源目录、Onboard 布局资源目录及 6 个安装步骤开关（启用方案、配置输入法并启用方案、首次部署 Rime、重载输入法、安装屏幕键盘布局、覆盖安装前备份）；“覆盖安装前备份”默认开启，重复安装/升级时默认覆盖旧文件并在事务中自动备份原文件。
- **卸载与回滚**：事务列表显示事务 ID、时间与文件数；下方提示将执行的恢复操作。
- **诊断日志**：完整环境检查报告与本次操作日志，支持一键复制。

## 安装流程与安全

- 预检确认输入法框架（fcitx5/fcitx4）、系统依赖、Rime 共享数据、librime/Lua、`rime_deployer`、Onboard、方案源与 Onboard 资源。
- 事务安装：通过 `FileTransaction` 先备份再原子写入；被覆盖文件、新增文件与权限记录在 `$XDG_STATE_HOME/t9linux/transactions/<id>/`。
- 写入内容仅位于用户目录：用户 Rime 目录（`xiaobai_simp.schema.yaml`、`xiaobai_simp.dict.yaml`、Lua/词典、`default.custom.yaml` 合并、`xiaobai_simp.custom.yaml`、`dicts/xiaobai_quick_phrase.dict.yaml`）、fcitx 用户 profile、`$XDG_DATA_HOME/onboard/layouts/`。不修改 `/usr/share/rime-data` 或 `/usr/share/onboard`。
- 用户快捷短语词库 `dicts/xiaobai_quick_phrase.dict.yaml` 仅在缺失时从方案模板创建；升级或 `--force` 覆盖安装时保留用户已填写的短语内容。
- 首次部署与重载在写入提交后执行；失败时返回错误并保留事务以便诊断/回滚。
- 支持 Deepin 25、OpenKylin 2.0 SP2、KylinOS V10 SP1、Kylin OS V11 与 UOS 20。
- 对 UOS 20 / KylinOS V10 SP1（librime 1.4.0）自动把方案中的数字键 `send_sequence` 适配为 `send: KP_N`（1–9；0 保持 `send: 0`）单键绑定，避免主键区数字进入 T9 编码，并保留其余内容与文件权限。
- 卸载/回滚按事务记录删除新增文件、还原被覆盖文件，并重新部署/重载（按需）。
- 缺失依赖的安装遵循两条路径，均需用户确认，不静默安装：
  - UOS 20：通过 `apt-get --print-uris` 解析完整依赖列表，使用 `apt download` 下载全部 `.deb` 到临时目录（`$TMPDIR` 或系统临时目录下的 `t9linux-deps-*`），再调用系统软件包安装器 `deepin-deb-installer` 批量安装；全程不调用 sudo/pkexec，无需开启开发者模式。
  - KylinOS V10 SP1（Ubuntu 20.04 基线）：包名映射为 `librime-data`、`librime-data-stroke`、`libopencc2-data`、`policykit-1` 等，使用 `pkexec` + `apt-get` 安装。
  - 其他环境：通过 `pkexec` + 系统包管理器执行。
- 随包 Rime Lua 运行库（仅 fcitx4 环境需要）可由安装/诊断流程部署到用户 `$XDG_CONFIG_HOME/fcitx/lib`。

## 命令行

```text
t9-installer                             启动图形安装向导
t9-installer --check [--json] [选项]     只读环境检查
t9-installer --install --yes [--json]    非交互安装
t9-installer --uninstall [--transaction ID] --yes [--json]
t9-installer --deps-plan [--json]        只读列出缺失依赖/建议安装方式
t9-installer --install-deps --yes [--json] 安装缺失依赖（UOS 本地下载 + 系统软件包安装器；其他环境 pkexec）
t9-installer --screenshot <PNG> [--page 0..3] [--lang auto|zh_CN|en_US]
t9-installer --self-test [--screenshot <PNG>]
```

常用选项：`--framework auto|fcitx5|fcitx4`、`--scheme-dir <目录>`、`--resources-dir <目录>`、`--no-enable-schema`、`--no-configure-fcitx`、`--no-deploy`、`--no-reload`、`--no-onboard`、`--force`（覆盖安装前备份，默认开启）、`--json`、`--yes`。

- 非交互写入必须显式 `--yes`；未指定 `--yes` 返回退出码 2。
- UOS 的 `--install-deps` 在下载完成后启动系统软件包安装器，返回 JSON 包含下载目录与 deb 列表；实际安装确认由安装器界面完成。
- `--screenshot` 使用离屏/显式平台渲染，不写用户目录。
- 图标同时提供 SVG 与多尺寸 PNG，避免 DTK5 在离线截图时写入 SVG 图标缓存。

## 测试

`tst_installer_core`（诊断/计划/安装/回滚逻辑与 JSON 输出）、`tst_installer_offscreen`（CLI 语法、中英文自检与离屏截图尺寸）、`tst_install_tree`（安装到独立前缀后在源码树外运行安装器与控制中心）。
