<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="en_US">
    <context>
        <name>AppIdentity</name>
        <message>
            <source>小白 T9 一键部署安装工具</source>
            <translation>Xiaobai T9 Installer</translation>
        </message>
        <message>
            <source>小白 T9 控制中心</source>
            <translation>Xiaobai T9 Control Center</translation>
        </message>
    </context>
    <context>
        <name>InstallerCli</name>
        <message>
            <source>
用法：
  %1                         启动原生 DTK/Qt 图形安装向导（默认）
  %1 --check [--json] [选项]   环境检查（只读，不写任何文件）
  %1 --install --yes [--json] [选项]
                             一键部署到当前用户目录（安装前自动备份，失败自动回滚）
  %1 --uninstall [--transaction ID] --yes [--json]
                             卸载并恢复最近一次（或指定）安装事务
  %1 --deps-plan [--json] [选项]
                             只读列出缺失依赖与建议的 pkexec 安装命令
  %1 --install-deps --yes [--json] [选项]
                             通过 pkexec 请求管理员授权安装缺失依赖
  %1 --screenshot &lt;文件.png&gt; [--page 0..3] [选项]
                             离屏渲染安装向导页面并保存截图
  %1 --self-test [--screenshot &lt;文件.png&gt;] [选项]
                             离屏启动并自检（窗口、页面、诊断数据）
  %1 --help | --version

通用选项：
  --framework &lt;auto|fcitx5|fcitx4&gt;  选择输入法框架（默认 auto：优先 fcitx5；fcitx4 已验证）
  --lang &lt;auto|zh_CN|en_US&gt;         界面语言（默认 auto：T9_LANG、系统 locale；未找到翻译时回退中文）
  --scheme-dir &lt;目录&gt;               指定 Rime 方案源目录（含 manifest.json）
  --resources-dir &lt;目录&gt;            指定 Onboard 布局资源目录（含 xiaobai-t9.onboard 与 xiaobai-t9.svg）
  --no-enable-schema                不合并 default.custom.yaml 启用方案
  --no-configure-fcitx              不写入 fcitx 用户配置（profile）
  --no-deploy                       不执行 rime_deployer 部署
  --no-reload                       不重载输入法
  --no-onboard                      不安装 Onboard T9 用户布局
  --force                           覆盖安装（冲突文件先备份）
  --json                            以 JSON 输出结果（非交互模式）
  --yes                             确认写入用户目录（非交互写入模式必填）
  --page &lt;0..3&gt;                     截图页面：0 环境检查、1 安装、2 卸载与回滚、3 诊断日志
  --transaction &lt;ID&gt;                指定要回滚的安装事务 ID

说明：
  - 所有写入仅限当前用户的 XDG 目录与用户 Rime 目录；绝不修改 /usr/share/rime-data。
  - 方案启用通过用户 Rime 目录的 default.custom.yaml（patch/schema_list/+）完成。
  - 依赖安装通过 pkexec 调用系统包管理器，需用户在授权对话框中确认。
  - fcitx4（UOS 20）与 fcitx5（Deepin 25）均已支持。</source>
            <translation>Usage:
  %1                         Launch the native DTK/Qt graphical installer wizard (default)
  %1 --check [--json] [options]   Environment check (read-only; writes nothing)
  %1 --install --yes [--json] [options]
                             Deploy to the current user's directories (automatic backup before install; automatic rollback on failure)
  %1 --uninstall [--transaction ID] --yes [--json]
                             Uninstall and restore the most recent (or specified) installation transaction
  %1 --deps-plan [--json] [options]
                             Read-only list of missing dependencies and suggested pkexec install commands
  %1 --install-deps --yes [--json] [options]
                             Request administrator authorization via pkexec to install missing dependencies
  %1 --screenshot &lt;file.png&gt; [--page 0..3] [options]
                             Render an installer wizard page offscreen and save a screenshot
  %1 --self-test [--screenshot &lt;file.png&gt;] [options]
                             Start offscreen and self-test (window, pages, diagnostics data)
  %1 --help | --version

Common options:
  --framework &lt;auto|fcitx5|fcitx4&gt;  Select input method framework (default auto: prefer fcitx5; fcitx4 is verified)
  --lang &lt;auto|zh_CN|en_US&gt;         UI language (default auto: T9_LANG, system locale; fall back to Chinese when no translation is found)
  --scheme-dir &lt;directory&gt;              Rime schema source directory (containing manifest.json)
  --resources-dir &lt;directory&gt;           Onboard layout resource directory (containing xiaobai-t9.onboard and xiaobai-t9.svg)
  --no-enable-schema                    Do not merge default.custom.yaml to enable the schema
  --no-configure-fcitx                  Do not write fcitx user configuration (profile)
  --no-deploy                           Do not run rime_deployer
  --no-reload                           Do not reload the input method
  --no-onboard                          Do not install the Onboard T9 user layout
  --force                               Overwrite installation (back up conflicting files first)
  --json                                Output results as JSON (non-interactive mode)
  --yes                                 Confirm writes to user directories (required for non-interactive write modes)
  --page &lt;0..3&gt;                         Screenshot page: 0 environment check, 1 install, 2 uninstall and rollback, 3 diagnostics log
  --transaction &lt;ID&gt;                    Installation transaction ID to roll back

Notes:
  - All writes are limited to the current user's XDG directories and Rime user directory; /usr/share/rime-data is never modified.
  - Schema activation is performed via default.custom.yaml (patch/schema_list/+) in the Rime user directory.
  - Dependency installation invokes the system package manager via pkexec and requires confirmation in the authorization dialog.
  - Both fcitx4 (UOS 20) and fcitx5 (Deepin 25) are supported.</translation>
        </message>
        <message>
            <source>t9-installer %1（%2）</source>
            <translation>t9-installer %1 (%2)</translation>
        </message>
        <message>
            <source>（GUI）</source>
            <translation>(GUI)</translation>
        </message>
        <message>
            <source>内部错误：options 为空</source>
            <translation>Internal error: options is null</translation>
        </message>
        <message>
            <source>只能指定一个操作模式（冲突选项：%1，已指定：%2）</source>
            <translation>Only one operation mode may be specified (conflicting option: %1, already specified: %2)</translation>
        </message>
        <message>
            <source>选项 %1 缺少参数</source>
            <translation>Option %1 requires a value</translation>
        </message>
        <message>
            <source>选项 %1 的参数不能为空</source>
            <translation>Option %1 value must not be empty</translation>
        </message>
        <message>
            <source>--lang 仅支持 auto、zh_CN 或 en_US：%1</source>
            <translation>--lang supports only auto, zh_CN or en_US: %1</translation>
        </message>
        <message>
            <source>只能指定一个操作模式（冲突选项：--screenshot，已指定：%1）</source>
            <translation>Only one operation mode may be specified (conflicting option: --screenshot, already specified: %1)</translation>
        </message>
        <message>
            <source>--page 必须是 0 到 3 之间的整数：%1</source>
            <translation>--page must be an integer between 0 and 3: %1</translation>
        </message>
        <message>
            <source>未知选项：%1（使用 --help 查看用法）</source>
            <translation>Unknown option: %1 (use --help for usage)</translation>
        </message>
        <message>
            <source>--framework 仅支持 auto、fcitx5 或 fcitx4：%1</source>
            <translation>--framework supports only auto, fcitx5 or fcitx4: %1</translation>
        </message>
        <message>
            <source>--json 只能与 --check、--install、--uninstall、--deps-plan 或 --install-deps 一起使用</source>
            <translation>--json can only be used with --check, --install, --uninstall, --deps-plan or --install-deps</translation>
        </message>
        <message>
            <source>--yes 只能与 --install、--uninstall 或 --install-deps 一起使用</source>
            <translation>--yes can only be used with --install, --uninstall or --install-deps</translation>
        </message>
        <message>
            <source>非交互模式 %1 必须显式追加 --yes，以确认会写入用户目录</source>
            <translation>Non-interactive mode %1 requires an explicit --yes to confirm writes to user directories</translation>
        </message>
        <message>
            <source>--transaction 只能与 --uninstall 一起使用</source>
            <translation>--transaction can only be used with --uninstall</translation>
        </message>
        <message>
            <source>--page 只能与 --screenshot 一起使用</source>
            <translation>--page can only be used with --screenshot</translation>
        </message>
        <message>
            <source>
用法：
  %1                         启动原生 DTK/Qt 图形安装向导（默认）
  %1 --check [--json] [选项]   环境检查（只读，不写任何文件）
  %1 --install --yes [--json] [选项]
                             一键部署到当前用户目录（安装前自动备份，失败自动回滚）
  %1 --uninstall [--transaction ID] --yes [--json]
                             卸载并恢复最近一次（或指定）安装事务
  %1 --deps-plan [--json] [选项]
                             只读列出缺失依赖与建议的 pkexec 安装命令
  %1 --install-deps --yes [--json] [选项]
                             通过 pkexec 请求管理员授权安装缺失依赖
  %1 --screenshot &lt;文件.png&gt; [--page 0..3] [选项]
                             离屏渲染安装向导页面并保存截图
  %1 --self-test [--screenshot &lt;文件.png&gt;] [选项]
                             离屏启动并自检（窗口、页面、诊断数据）
  %1 --help | --version

通用选项：
  --framework &lt;auto|fcitx5|fcitx4&gt;  选择输入法框架（默认 auto：UOS V20 选 fcitx4，其他环境优先 fcitx5）
  --lang &lt;auto|zh_CN|en_US&gt;         界面语言（默认 auto：T9_LANG、系统 locale；未找到翻译时回退中文）
  --scheme-dir &lt;目录&gt;               指定 Rime 方案源目录（含 manifest.json）
  --resources-dir &lt;目录&gt;            指定 Onboard 布局资源目录（含 xiaobai-t9.onboard 与 xiaobai-t9.svg）
  --no-enable-schema                不合并 default.custom.yaml 启用方案
  --no-configure-fcitx              不写入 fcitx 用户配置（profile）
  --no-deploy                       不执行 rime_deployer 部署
  --no-reload                       不重载输入法
  --no-onboard                      不安装 Onboard T9 用户布局
  --force                           覆盖安装（冲突文件先备份）
  --json                            以 JSON 输出结果（非交互模式）
  --yes                             确认写入用户目录（非交互写入模式必填）
  --page &lt;0..3&gt;                     截图页面：0 环境检查、1 安装、2 卸载与回滚、3 诊断日志
  --transaction &lt;ID&gt;                指定要回滚的安装事务 ID

说明：
  - 所有写入仅限当前用户的 XDG 目录与用户 Rime 目录；绝不修改 /usr/share/rime-data。
  - 方案启用通过用户 Rime 目录的 default.custom.yaml（patch/schema_list/+）完成。
  - 依赖安装通过 pkexec 调用系统包管理器，需用户在授权对话框中确认。
  - fcitx4 在 UOS V20 验证（默认输入法框架）；其他环境的 fcitx4 仅保留检测与适配。</source>
            <translation>Usage:
  %1                         Launch the native DTK/Qt graphical installer wizard (default)
  %1 --check [--json] [options]   Environment check (read-only; writes nothing)
  %1 --install --yes [--json] [options]
                             Deploy to the current user's directories (automatic backup before install; automatic rollback on failure)
  %1 --uninstall [--transaction ID] --yes [--json]
                             Uninstall and restore the most recent (or specified) installation transaction
  %1 --deps-plan [--json] [options]
                             Read-only list of missing dependencies and suggested pkexec install commands
  %1 --install-deps --yes [--json] [options]
                             Request administrator authorization via pkexec to install missing dependencies
  %1 --screenshot &lt;file.png&gt; [--page 0..3] [options]
                             Render an installer wizard page offscreen and save a screenshot
  %1 --self-test [--screenshot &lt;file.png&gt;] [options]
                             Start offscreen and self-test (window, pages, diagnostics data)
  %1 --help | --version

Common options:
  --framework &lt;auto|fcitx5|fcitx4&gt;  Select input method framework (default auto: UOS V20 selects fcitx4; other environments prefer fcitx5)
  --lang &lt;auto|zh_CN|en_US&gt;         UI language (default auto: T9_LANG, system locale; fall back to Chinese when no translation is found)
  --scheme-dir &lt;directory&gt;              Rime schema source directory (containing manifest.json)
  --resources-dir &lt;directory&gt;           Onboard layout resource directory (containing xiaobai-t9.onboard and xiaobai-t9.svg)
  --no-enable-schema                    Do not merge default.custom.yaml to enable the schema
  --no-configure-fcitx                  Do not write fcitx user configuration (profile)
  --no-deploy                           Do not run rime_deployer
  --no-reload                           Do not reload the input method
  --no-onboard                          Do not install the Onboard T9 user layout
  --force                               Overwrite installation (back up conflicting files first)
  --json                                Output results as JSON (non-interactive mode)
  --yes                                 Confirm writes to user directories (required for non-interactive write modes)
  --page &lt;0..3&gt;                         Screenshot page: 0 environment check, 1 install, 2 uninstall and rollback, 3 diagnostics log
  --transaction &lt;ID&gt;                    Installation transaction ID to roll back

Notes:
  - All writes are limited to the current user's XDG directories and Rime user directory; /usr/share/rime-data is never modified.
  - Schema activation is performed via default.custom.yaml (patch/schema_list/+) in the Rime user directory.
  - Dependency installation invokes the system package manager via pkexec and requires confirmation in the authorization dialog.
  - fcitx4 is verified on UOS V20 (the default input method framework); on other environments fcitx4 keeps detection and adaptation only.</translation>
        </message>
    </context>
    <context>
        <name>InstallerCore</name>
        <message>
            <source>是</source>
            <translation>Yes</translation>
        </message>
        <message>
            <source>否</source>
            <translation>No</translation>
        </message>
        <message>
            <source>不是普通文件：%1</source>
            <translation>Not a regular file: %1</translation>
        </message>
        <message>
            <source>文件过大（超过 %1 字节）：%2</source>
            <translation>File too large (exceeds %1 bytes): %2</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 的 schema 不合法：%1</source>
            <translation>Invalid schema in manifest.json: %1</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 的 files 必须是数组</source>
            <translation>"files" in manifest.json must be an array</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 的 files 不能为空</source>
            <translation>"files" in manifest.json must not be empty</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 的 files 只能包含字符串</source>
            <translation>"files" in manifest.json may only contain strings</translation>
        </message>
        <message>
            <source>方案文件不能是符号链接：%1</source>
            <translation>Schema file must not be a symbolic link: %1</translation>
        </message>
        <message>
            <source>通过</source>
            <translation>Pass</translation>
        </message>
        <message>
            <source>提醒</source>
            <translation>Warning</translation>
        </message>
        <message>
            <source>阻塞</source>
            <translation>Blocked</translation>
        </message>
        <message>
            <source>信息</source>
            <translation>Info</translation>
        </message>
        <message>
            <source>方案源目录为空</source>
            <translation>Schema source directory is empty</translation>
        </message>
        <message>
            <source>方案源目录不存在：%1</source>
            <translation>Schema source directory does not exist: %1</translation>
        </message>
        <message>
            <source>方案源目录缺少有效的 manifest.json：%1</source>
            <translation>Schema source directory has no valid manifest.json: %1</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 过大：%1</source>
            <translation>manifest.json is too large: %1</translation>
        </message>
        <message>
            <source>无法读取方案清单：%1（%2）</source>
            <translation>Cannot read schema manifest: %1 (%2)</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 不是有效 JSON 对象：%1</source>
            <translation>manifest.json is not a valid JSON object: %1</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 中的文件路径不合法：%1</source>
            <translation>Invalid file path in manifest.json: %1</translation>
        </message>
        <message>
            <source>方案清单列出的文件缺失：%1</source>
            <translation>File listed in manifest.json is missing: %1</translation>
        </message>
        <message>
            <source>方案清单未列出主方案文件 %1（schema：%2）</source>
            <translation>manifest.json does not list the main schema file %1 (schema: %2)</translation>
        </message>
        <message>
            <source>Onboard 布局资源目录为空</source>
            <translation>Onboard layout resource directory is empty</translation>
        </message>
        <message>
            <source>Onboard 布局资源目录不存在：%1</source>
            <translation>Onboard layout resource directory does not exist: %1</translation>
        </message>
        <message>
            <source>Onboard 布局资源不能是符号链接：%1</source>
            <translation>Onboard layout resource must not be a symbolic link: %1</translation>
        </message>
        <message>
            <source>Onboard 布局资源缺少文件：%1（需要 %2 与配套 %3）</source>
            <translation>Onboard layout resource is missing file: %1 (requires %2 and matching %3)</translation>
        </message>
        <message>
            <source>未配置方案目录</source>
            <translation>No schema directory configured</translation>
        </message>
        <message>
            <source>未找到有效的方案目录（已搜索 %1 个候选路径）；首个无效候选 %2：%3</source>
            <translation>No valid schema directory found (%1 candidate path(s) searched); first invalid candidate %2: %3</translation>
        </message>
        <message>
            <source>未配置 Onboard 布局资源目录</source>
            <translation>No Onboard layout resource directory configured</translation>
        </message>
        <message>
            <source>未找到有效的 Onboard 布局资源目录（已搜索 %1 个候选路径）；首个无效候选 %2：%3</source>
            <translation>No valid Onboard layout resource directory found (%1 candidate path(s) searched); first invalid candidate %2: %3</translation>
        </message>
        <message>
            <source>：</source>
            <translation>: </translation>
        </message>
        <message>
            <source>（%1）</source>
            <translation> (%1)</translation>
        </message>
        <message>
            <source>未知发行版</source>
            <translation>Unknown distribution</translation>
        </message>
        <message>
            <source>运行环境</source>
            <translation>Runtime environment</translation>
        </message>
        <message>
            <source>系统信息</source>
            <translation>System information</translation>
        </message>
        <message>
            <source>系统：%1；内核：%2；架构：%3；glibc：%4；Qt %5（运行时 %6）/ DTK %7（%8）</source>
            <translation>System: %1; kernel: %2; architecture: %3; glibc: %4; Qt %5 (runtime %6) / DTK %7 (%8)</translation>
        </message>
        <message>
            <source>未知</source>
            <translation>Unknown</translation>
        </message>
        <message>
            <source>glibc 版本</source>
            <translation>glibc version</translation>
        </message>
        <message>
            <source>glibc 版本 %1 低于 2.28；当前构建仅在 Deepin 25（glibc 2.36+）实际验证</source>
            <translation>glibc version %1 is below 2.28; this build is verified only on Deepin 25 (glibc 2.36+)</translation>
        </message>
        <message>
            <source>旧环境需自行验证兼容性后再安装</source>
            <translation>Verify compatibility yourself before installing in legacy environments</translation>
        </message>
        <message>
            <source>（fcitx4 适配仅完成代码级设计与检测，尚未在真机验证）</source>
            <translation> (fcitx4 support covers code-level design and detection only; not yet verified on real hardware)</translation>
        </message>
        <message>
            <source>输入法框架</source>
            <translation>Input method framework</translation>
        </message>
        <message>
            <source>未检测到 fcitx4 或 fcitx5 输入法框架（或缺少 Rime 插件）</source>
            <translation>No fcitx4 or fcitx5 input method framework detected (or Rime addon missing)</translation>
        </message>
        <message>
            <source>安装 fcitx5 与 fcitx5-rime 后重新检查（当前仅验证 fcitx5）</source>
            <translation>Install fcitx5 and fcitx5-rime, then check again (only fcitx5 is currently verified)</translation>
        </message>
        <message>
            <source>输入法框架（%1）</source>
            <translation>Input method framework (%1)</translation>
        </message>
        <message>
            <source>未找到 %1 可执行文件</source>
            <translation>%1 executable not found</translation>
        </message>
        <message>
            <source>安装 %1 与 %2</source>
            <translation>Install %1 and %2</translation>
        </message>
        <message>
            <source>已找到 %1，但缺少 Rime 插件配置：%2</source>
            <translation>Found %1, but the Rime addon configuration is missing: %2</translation>
        </message>
        <message>
            <source>未找到 addon/inputmethod 配置</source>
            <translation>addon/inputmethod configuration not found</translation>
        </message>
        <message>
            <source>安装 %1</source>
            <translation>Install %1</translation>
        </message>
        <message>
            <source>已安装并具备 Rime 插件（%1），但守护进程未运行；安装时将跳过重载输入法</source>
            <translation>Installed with the Rime addon (%1), but the daemon is not running; input method reload will be skipped during installation</translation>
        </message>
        <message>
            <source>启动 %1（例如 `%1 -d`）或注销重新登录后再部署/重载</source>
            <translation>Start %1 (for example `%1 -d`) or log out and back in before deploying/reloading</translation>
        </message>
        <message>
            <source>已安装并运行；Rime 插件：%1；控制工具：%2</source>
            <translation>Installed and running; Rime addon: %1; control tool: %2</translation>
        </message>
        <message>
            <source>未找到</source>
            <translation>Not found</translation>
        </message>
        <message>
            <source>检测到 Fcitx 4（%1）；当前优先使用 Fcitx 5</source>
            <translation>Fcitx 4 detected (%1); Fcitx 5 is currently preferred</translation>
        </message>
        <message>
            <source>如确需使用 fcitx4，可通过 --framework fcitx4 显式选择</source>
            <translation>If you really need fcitx4, select it explicitly with --framework fcitx4</translation>
        </message>
        <message>
            <source>检测到 Fcitx 5（%1），但当前自动选择 Fcitx 4；未使用</source>
            <translation>Fcitx 5 detected (%1), but Fcitx 4 is auto-selected; Fcitx 5 is not used</translation>
        </message>
        <message>
            <source>所选输入法框架</source>
            <translation>Selected input method framework</translation>
        </message>
        <message>
            <source>已指定 %1，但检测到的可用框架是 %2</source>
            <translation>%1 was specified, but the detected available framework is %2</translation>
        </message>
        <message>
            <source>改选“自动选择”，或先安装 %1 与 %2</source>
            <translation>Switch to "Auto (recommended)", or install %1 and %2 first</translation>
        </message>
        <message>
            <source>（fcitx4 用户目录为设计适配，未验证）</source>
            <translation> (fcitx4 user directory is a design adaptation, unverified)</translation>
        </message>
        <message>
            <source>Rime 方案</source>
            <translation>Rime schema</translation>
        </message>
        <message>
            <source>Rime 用户目录</source>
            <translation>Rime user directory</translation>
        </message>
        <message>
            <source>用户 Rime 目录不可写：%1</source>
            <translation>Rime user directory is not writable: %1</translation>
        </message>
        <message>
            <source>检查目录权限后重试</source>
            <translation>Check directory permissions and retry</translation>
        </message>
        <message>
            <source>用户 Rime 目录尚不存在（安装时创建）：%1</source>
            <translation>Rime user directory does not exist yet (created during installation): %1</translation>
        </message>
        <message>
            <source>无需处理，安装器会自动创建</source>
            <translation>No action needed; the installer creates it automatically</translation>
        </message>
        <message>
            <source>用户 Rime 目录可用：%1</source>
            <translation>Rime user directory is usable: %1</translation>
        </message>
        <message>
            <source>Rime 共享数据</source>
            <translation>Rime shared data</translation>
        </message>
        <message>
            <source>未找到 Rime 共享数据目录（/usr/share/rime-data 等）</source>
            <translation>Rime shared data directory not found (/usr/share/rime-data, etc.)</translation>
        </message>
        <message>
            <source>安装 rime-prelude 等 Rime 数据包</source>
            <translation>Install Rime data packages such as rime-prelude</translation>
        </message>
        <message>
            <source>共享数据目录缺少 default.yaml：%1</source>
            <translation>Shared data directory is missing default.yaml: %1</translation>
        </message>
        <message>
            <source>、</source>
            <translation>, </translation>
        </message>
        <message>
            <source>安装 rime-prelude（提供 default.yaml）</source>
            <translation>Install rime-prelude (provides default.yaml)</translation>
        </message>
        <message>
            <source>共享数据目录：%1（default.yaml 存在，安装器不会修改它）</source>
            <translation>Shared data directory: %1 (default.yaml exists; the installer will not modify it)</translation>
        </message>
        <message>
            <source>已找到：%1</source>
            <translation>Found: %1</translation>
        </message>
        <message>
            <source>未找到 rime_deployer</source>
            <translation>rime_deployer not found</translation>
        </message>
        <message>
            <source>安装 librime-bin（提供 rime_deployer）</source>
            <translation>Install librime-bin (provides rime_deployer)</translation>
        </message>
        <message>
            <source>librime 运行库</source>
            <translation>librime runtime library</translation>
        </message>
        <message>
            <source>librime 运行库：%1%2</source>
            <translation>librime runtime library: %1%2</translation>
        </message>
        <message>
            <source>未找到 librime 运行库（librime.so.1）</source>
            <translation>librime runtime library not found (librime.so.1)</translation>
        </message>
        <message>
            <source>安装 librime1；否则 rime_deployer 可能无法运行</source>
            <translation>Install librime1; otherwise rime_deployer may fail to run</translation>
        </message>
        <message>
            <source>Lua 插件</source>
            <translation>Lua addon</translation>
        </message>
        <message>
            <source>已发现 Lua 插件（插件目录：%1）</source>
            <translation>Lua addon found (plugin directories: %1)</translation>
        </message>
        <message>
            <source>未发现 librime Lua 插件（emoji、学习记录与编码提示依赖 Lua）</source>
            <translation>librime Lua addon not found (emoji, learning records and code hints depend on Lua)</translation>
        </message>
        <message>
            <source>OpenCC 简繁转换</source>
            <translation>OpenCC simplified/traditional conversion</translation>
        </message>
        <message>
            <source>OpenCC 配置：%1</source>
            <translation>OpenCC configuration: %1</translation>
        </message>
        <message>
            <source>未找到 /usr/share/opencc/t2s.json（方案 simplifier 需要 OpenCC 配置）</source>
            <translation>/usr/share/opencc/t2s.json not found (the schema simplifier needs an OpenCC configuration)</translation>
        </message>
        <message>
            <source>安装 libopencc-data，或在用户目录的 xiaobai_simp.custom.yaml 中调整 simplifier/opencc_config</source>
            <translation>Install libopencc-data, or adjust simplifier/opencc_config in xiaobai_simp.custom.yaml in the user directory</translation>
        </message>
        <message>
            <source>方案源文件</source>
            <translation>Schema source files</translation>
        </message>
        <message>
            <source>未找到方案源目录</source>
            <translation>Schema source directory not found</translation>
        </message>
        <message>
            <source>使用 --scheme-dir 指定含 manifest.json 的方案目录，或安装 t9linux 方案资源到 share/t9linux/scheme</source>
            <translation>Use --scheme-dir to point to a schema directory containing manifest.json, or install the t9linux schema resources to share/t9linux/scheme</translation>
        </message>
        <message>
            <source>修复方案目录后重新检查</source>
            <translation>Fix the schema directory and check again</translation>
        </message>
        <message>
            <source>方案目录：%1（schema：%2，版本：%3，文件数：%4）</source>
            <translation>Schema directory: %1 (schema: %2, version: %3, files: %4)</translation>
        </message>
        <message>
            <source>未标注</source>
            <translation>Not specified</translation>
        </message>
        <message>
            <source>方案启用状态</source>
            <translation>Schema activation status</translation>
        </message>
        <message>
            <source>无法读取用户 custom patch：%1（%2）</source>
            <translation>Cannot read the user custom patch: %1 (%2)</translation>
        </message>
        <message>
            <source>检查文件权限后重试</source>
            <translation>Check file permissions and retry</translation>
        </message>
        <message>
            <source>方案 %1 已启用（%2）</source>
            <translation>Schema %1 is enabled (%2)</translation>
        </message>
        <message>
            <source>现有 %1 无法安全合并：%2</source>
            <translation>Existing %1 cannot be merged safely: %2</translation>
        </message>
        <message>
            <source>手动修复该文件（需为 flow mapping 的 patch 块）后重试</source>
            <translation>Fix the file manually (it must be a flow mapping patch block) and retry</translation>
        </message>
        <message>
            <source>Onboard 键盘</source>
            <translation>Onboard keyboard</translation>
        </message>
        <message>
            <source>Onboard 虚拟键盘</source>
            <translation>Onboard virtual keyboard</translation>
        </message>
        <message>
            <source>已安装：%1</source>
            <translation>Installed: %1</translation>
        </message>
        <message>
            <source>未安装 Onboard（可选；不安装则跳过屏幕键盘布局）</source>
            <translation>Onboard is not installed (optional; skip the on-screen keyboard layout if not installed)</translation>
        </message>
        <message>
            <source>安装 onboard 后可在控制中心启动 T9 屏幕键盘</source>
            <translation>Install onboard to start the T9 on-screen keyboard from the Control Center</translation>
        </message>
        <message>
            <source>T9 布局资源</source>
            <translation>T9 layout resources</translation>
        </message>
        <message>
            <source>未找到 Onboard T9 布局资源</source>
            <translation>Onboard T9 layout resources not found</translation>
        </message>
        <message>
            <source>使用 --resources-dir 指定含 xiaobai-t9.onboard 与 xiaobai-t9.svg 的目录，或安装 t9linux Onboard 资源到 share/t9linux/onboard</source>
            <translation>Use --resources-dir to point to a directory containing xiaobai-t9.onboard and xiaobai-t9.svg, or install the t9linux Onboard resources to share/t9linux/onboard</translation>
        </message>
        <message>
            <source>布局资源目录：%1（xiaobai-t9.onboard + xiaobai-t9.svg）</source>
            <translation>Layout resource directory: %1 (xiaobai-t9.onboard + xiaobai-t9.svg)</translation>
        </message>
        <message>
            <source>Onboard 用户布局目录</source>
            <translation>Onboard user layout directory</translation>
        </message>
        <message>
            <source>用户布局目录不可写：%1</source>
            <translation>User layout directory is not writable: %1</translation>
        </message>
        <message>
            <source>检查目录权限；Onboard 布局安装将失败</source>
            <translation>Check directory permissions; Onboard layout installation will fail</translation>
        </message>
        <message>
            <source>用户布局目录可用：%1%2</source>
            <translation>User layout directory is usable: %1%2</translation>
        </message>
        <message>
            <source>（安装时创建）</source>
            <translation> (created during installation)</translation>
        </message>
        <message>
            <source>T9 布局安装状态</source>
            <translation>T9 layout installation status</translation>
        </message>
        <message>
            <source>已存在 xiaobai-t9 用户布局文件（安装时会先备份再更新）</source>
            <translation>The xiaobai-t9 user layout file already exists (backed up before updating during installation)</translation>
        </message>
        <message>
            <source>尚未安装 xiaobai-t9 用户布局（安装时写入用户布局目录）</source>
            <translation>The xiaobai-t9 user layout is not installed yet (written to the user layout directory during installation)</translation>
        </message>
        <message>
            <source>当前输入法</source>
            <translation>Current input method</translation>
        </message>
        <message>
            <source>无法读取当前输入法名称（输出为空）</source>
            <translation>Cannot read the current input method name (empty output)</translation>
        </message>
        <message>
            <source>当前输入法：%1</source>
            <translation>Current input method: %1</translation>
        </message>
        <message>
            <source>无法读取当前输入法：%1</source>
            <translation>Cannot read the current input method: %1</translation>
        </message>
        <message>
            <source>输入法守护进程未运行，无法读取当前输入法</source>
            <translation>The input method daemon is not running; cannot read the current input method</translation>
        </message>
        <message>
            <source>依赖与事务</source>
            <translation>Dependencies and transactions</translation>
        </message>
        <message>
            <source>安装事务</source>
            <translation>Installation transactions</translation>
        </message>
        <message>
            <source>尚无已提交的安装事务</source>
            <translation>No committed installation transactions yet</translation>
        </message>
        <message>
            <source>检测到 %1 次已提交的安装事务，可在“卸载/回滚”页恢复</source>
            <translation>Detected %1 committed installation transaction(s); restore them on the "Uninstall &amp; Rollback" page</translation>
        </message>
        <message>
            <source>回滚前会先备份当前状态；回滚后可重新安装</source>
            <translation>The current state is backed up before rollback; you can reinstall afterward</translation>
        </message>
        <message>
            <source>依赖检查</source>
            <translation>Dependency check</translation>
        </message>
        <message>
            <source>未发现缺失依赖</source>
            <translation>No missing dependencies</translation>
        </message>
        <message>
            <source>缺少依赖：%1；建议命令：%2</source>
            <translation>Missing dependencies: %1; suggested command: %2</translation>
        </message>
        <message>
            <source>可在“环境检查”页点击“安装缺失依赖…”（pkexec 会请求管理员授权），或手动执行上述命令</source>
            <translation>Click "Install missing dependencies…" on the "Environment Check" page (pkexec requests administrator authorization), or run the command above manually</translation>
        </message>
        <message>
            <source>缺少依赖：%1（%2）</source>
            <translation>Missing dependencies: %1 (%2)</translation>
        </message>
        <message>
            <source>请手动安装：%1</source>
            <translation>Install manually: %1</translation>
        </message>
        <message>
            <source>内部错误：request 为空</source>
            <translation>Internal error: request is null</translation>
        </message>
        <message>
            <source>环境检查存在阻塞项：%1</source>
            <translation>The environment check has blocking items: %1</translation>
        </message>
        <message>
            <source>未知原因</source>
            <translation>Unknown reason</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>方案源文件无效</source>
            <translation>Schema source files are invalid</translation>
        </message>
        <message>
            <source>未选择可用的输入法框架</source>
            <translation>No usable input method framework selected</translation>
        </message>
        <message>
            <source>未找到有效的 Onboard 布局资源</source>
            <translation>No valid Onboard layout resources found</translation>
        </message>
        <message>
            <source>内部错误：command 为空</source>
            <translation>Internal error: command is null</translation>
        </message>
        <message>
            <source>没有缺失的依赖</source>
            <translation>No missing dependencies</translation>
        </message>
        <message>
            <source>无法构造依赖安装命令</source>
            <translation>Cannot build dependency installation command</translation>
        </message>
        <message>
            <source>小白 T9 安装器 · 环境检查
</source>
            <translation>Xiaobai T9 Installer · Environment Check
</translation>
        </message>
        <message>
            <source>[%1] %2 · %3：%4
</source>
            <translation>[%1] %2 · %3: %4
</translation>
        </message>
        <message>
            <source>       建议：%1
</source>
            <translation>       Suggestion: %1
</translation>
        </message>
        <message>
            <source>—— 汇总 ——
</source>
            <translation>—— Summary ——
</translation>
        </message>
        <message>
            <source>共 %1 项：通过 %2，提醒 %3，阻塞 %4，信息 %5
</source>
            <translation>Total %1 item(s): pass %2, warning %3, blocked %4, info %5
</translation>
        </message>
        <message>
            <source>选定框架：%1
</source>
            <translation>Selected framework: %1
</translation>
        </message>
        <message>
            <source>无（未检测到可用框架）</source>
            <translation>None (no usable framework detected)</translation>
        </message>
        <message>
            <source>方案目录：%1
</source>
            <translation>Schema directory: %1
</translation>
        </message>
        <message>
            <source>Onboard 资源目录：%1
</source>
            <translation>Onboard resource directory: %1
</translation>
        </message>
        <message>
            <source>缺失依赖：%1
</source>
            <translation>Missing dependencies: %1
</translation>
        </message>
        <message>
            <source>无</source>
            <translation>None</translation>
        </message>
        <message>
            <source>依赖安装命令：%1
</source>
            <translation>Dependency install command: %1
</translation>
        </message>
        <message>
            <source>依赖安装命令：无法生成（%1）
</source>
            <translation>Dependency install command: cannot be generated (%1)
</translation>
        </message>
        <message>
            <source>结论：环境满足安装条件，可执行一键部署
</source>
            <translation>Conclusion: environment meets installation requirements; one-click deployment is available
</translation>
        </message>
        <message>
            <source>结论：存在 %1 项阻塞，暂不能安装
</source>
            <translation>Conclusion: %1 blocking item(s); installation is not possible yet
</translation>
        </message>
        <message>
            <source>结果：%1
</source>
            <translation>Result: %1
</translation>
        </message>
        <message>
            <source>成功</source>
            <translation>Success</translation>
        </message>
        <message>
            <source>失败</source>
            <translation>Failed</translation>
        </message>
        <message>
            <source>回滚：%1
</source>
            <translation>Rollback: %1
</translation>
        </message>
        <message>
            <source>已完成（用户目录已恢复安装前状态）</source>
            <translation>Completed (user directories restored to pre-install state)</translation>
        </message>
        <message>
            <source>未回滚（请查看错误信息并人工检查）</source>
            <translation>Not rolled back (check the error message and inspect manually)</translation>
        </message>
        <message>
            <source>事务 ID：%1
</source>
            <translation>Transaction ID: %1
</translation>
        </message>
        <message>
            <source>（无）</source>
            <translation>(none)</translation>
        </message>
        <message>
            <source>框架：%1
</source>
            <translation>Framework: %1
</translation>
        </message>
        <message>
            <source>Rime 用户目录：%1
</source>
            <translation>Rime user directory: %1
</translation>
        </message>
        <message>
            <source>fcitx 配置：%1
</source>
            <translation>fcitx configuration: %1
</translation>
        </message>
        <message>
            <source>Rime 共享数据：%1
</source>
            <translation>Rime shared data: %1
</translation>
        </message>
        <message>
            <source>已部署 Rime：%1
</source>
            <translation>Rime deployed: %1
</translation>
        </message>
        <message>
            <source>已重载输入法：%1
</source>
            <translation>Input method reloaded: %1
</translation>
        </message>
        <message>
            <source>写入/变更路径：
</source>
            <translation>Written/changed paths:
</translation>
        </message>
        <message>
            <source>Onboard 布局目标：
</source>
            <translation>Onboard layout targets:
</translation>
        </message>
        <message>
            <source>警告：
</source>
            <translation>Warnings:
</translation>
        </message>
        <message>
            <source>错误：%1
</source>
            <translation>Error: %1
</translation>
        </message>
        <message>
            <source>== 小白 T9 一键部署安装 ==
</source>
            <translation>== Xiaobai T9 One-click Deployment ==
</translation>
        </message>
        <message>
            <source>方案来源：%1
</source>
            <translation>Schema source: %1
</translation>
        </message>
        <message>
            <source>目标框架：%1
</source>
            <translation>Target framework: %1
</translation>
        </message>
        <message>
            <source>选项：启用方案=%1，配置 fcitx=%2，部署 Rime=%3，重载输入法=%4，安装 Onboard 布局=%5，覆盖=%6
</source>
            <translation>Options: enable schema=%1, configure fcitx=%2, deploy Rime=%3, reload input method=%4, install Onboard layout=%5, overwrite=%6
</translation>
        </message>
        <message>
            <source>步骤计划：
</source>
            <translation>Step plan:
</translation>
        </message>
        <message>
            <source>== 小白 T9 卸载/回滚 ==
</source>
            <translation>== Xiaobai T9 Uninstall / Rollback ==
</translation>
        </message>
        <message>
            <source>（未指定，恢复最近一次安装事务）</source>
            <translation>(not specified; restoring the most recent installation transaction)</translation>
        </message>
        <message>
            <source>恢复事务数：%1
</source>
            <translation>Transactions restored: %1
</translation>
        </message>
        <message>
            <source>重新部署 Rime：%1
</source>
            <translation>Rime redeployed: %1
</translation>
        </message>
        <message>
            <source>重载输入法：%1
</source>
            <translation>Input method reloaded: %1
</translation>
        </message>
        <message>
            <source>恢复路径：
</source>
            <translation>Restored paths:
</translation>
        </message>
        <message>
            <source>非交互安装必须显式传入 --yes</source>
            <translation>Non-interactive installation requires an explicit --yes</translation>
        </message>
        <message>
            <source>环境检查未通过，拒绝安装：
</source>
            <translation>Environment check failed; installation refused:
</translation>
        </message>
        <message>
            <source>无法构造安装请求：%1</source>
            <translation>Cannot build installation request: %1</translation>
        </message>
        <message>
            <source>非交互卸载/回滚必须显式传入 --yes</source>
            <translation>Non-interactive uninstall/rollback requires an explicit --yes</translation>
        </message>
        <message>
            <source>== 小白 T9 依赖计划 ==
</source>
            <translation>== Xiaobai T9 Dependency Plan ==
</translation>
        </message>
        <message>
            <source>缺失依赖：无
</source>
            <translation>Missing dependencies: none
</translation>
        </message>
        <message>
            <source>建议命令：%1
</source>
            <translation>Suggested command: %1
</translation>
        </message>
        <message>
            <source>说明：该命令通过 pkexec 请求管理员授权；执行需显式运行 --install-deps --yes
</source>
            <translation>Note: this command requests administrator authorization via pkexec; run --install-deps --yes explicitly to execute it
</translation>
        </message>
        <message>
            <source>无法生成安装命令：%1
</source>
            <translation>Cannot build install command: %1
</translation>
        </message>
        <message>
            <source>非交互安装依赖必须显式传入 --yes</source>
            <translation>Non-interactive dependency installation requires an explicit --yes</translation>
        </message>
        <message>
            <source>没有缺失的依赖，无需安装。
</source>
            <translation>No missing dependencies; nothing to install.
</translation>
        </message>
        <message>
            <source>无法构造依赖安装命令：%1</source>
            <translation>Cannot build dependency installation command: %1</translation>
        </message>
        <message>
            <source>== 小白 T9 依赖安装（pkexec）==
</source>
            <translation>== Xiaobai T9 Dependency Installation (pkexec) ==
</translation>
        </message>
        <message>
            <source>命令：%1
</source>
            <translation>Command: %1
</translation>
        </message>
        <message>
            <source>标准输出：
%1
</source>
            <translation>Standard output:
%1
</translation>
        </message>
        <message>
            <source>标准错误：
%1
</source>
            <translation>Standard error:
%1
</translation>
        </message>
        <message>
            <source>系统 librime 缺少 Lua 插件，已部署随包 Rime Lua 运行库（%1，用户目录 %2）</source>
            <translation>The system librime lacks the Lua addon; the bundled Rime Lua runtime was deployed (%1, user directory %2)</translation>
        </message>
        <message>
            <source>随包 Rime Lua 运行库可用（%1），安装时将部署到用户目录 %2</source>
            <translation>Bundled Rime Lua runtime available (%1); it will be deployed to the user directory %2 on installation</translation>
        </message>
        <message>
            <source>安装 librime-plugin-lua，或使用包含随包 Rime Lua 运行库的安装包</source>
            <translation>Install librime-plugin-lua, or use an installation package that includes the bundled Rime Lua runtime</translation>
        </message>
        <message>
            <source>有效方案清单：%1</source>
            <translation>Effective scheme list: %1</translation>
        </message>
        <message>
            <source>安装时将追加 schema_list/+ 以启用方案</source>
            <translation>schema_list/+ will be appended during installation to enable the scheme</translation>
        </message>
        <message>
            <source>方案 %1 尚未启用；安装时将按共享目录实际可用方案合并写入 %2 的有效 schema_list（不修改 /usr/share/rime-data）；%3</source>
            <translation>Scheme %1 is not enabled yet; during installation the effective schema_list will be merged into %2 based on the schemes actually available in the shared directory (without modifying /usr/share/rime-data); %3</translation>
        </message>
        <message>
            <source>安装时自动处理，也可手动在 default.custom.yaml 中编辑 schema_list</source>
            <translation>Handled automatically during installation; you can also edit schema_list manually in default.custom.yaml</translation>
        </message>
        <message>
            <source>安装 %1（当前环境未提供对应的 Rime 插件包）</source>
            <translation>Install %1 (no matching Rime plugin package is available in this environment)</translation>
        </message>
        <message>
            <source>（UOS V20 默认 fcitx4 输入法栈）</source>
            <translation> (UOS V20 default fcitx4 input method stack)</translation>
        </message>
        <message>
            <source>（fcitx4 适配仅在 UOS V20 验证，其他环境未验证）</source>
            <translation> (fcitx4 support is verified only on UOS V20 and is unverified on other environments)</translation>
        </message>
        <message>
            <source>未检测到 fcitx4 输入法框架（或缺少 Rime 插件）</source>
            <translation>No fcitx4 input method framework detected (or the Rime plugin is missing)</translation>
        </message>
        <message>
            <source>安装 fcitx 与 fcitx-rime 后重新检查</source>
            <translation>Install fcitx and fcitx-rime, then check again</translation>
        </message>
        <message>
            <source>未找到 %1 可执行文件%2</source>
            <translation>%1 executable not found%2</translation>
        </message>
        <message>
            <source>已找到 %1，但缺少 Rime 插件配置：%2%3</source>
            <translation>Found %1, but the Rime addon configuration is missing: %2%3</translation>
        </message>
        <message>
            <source>当前环境未提供对应的 Rime 插件包；请手动安装与系统匹配的 Rime 插件</source>
            <translation>No matching Rime plugin package is available in this environment; install a Rime plugin matching the system manually</translation>
        </message>
        <message>
            <source>已安装并具备 Rime 插件（%1），但守护进程未运行；安装时将跳过重载输入法%2</source>
            <translation>Installed with the Rime addon (%1), but the daemon is not running; input method reload will be skipped during installation%2</translation>
        </message>
        <message>
            <source>已安装并运行；Rime 插件：%1；控制工具：%2%3</source>
            <translation>Installed and running; Rime addon: %1; control tool: %2%3</translation>
        </message>
        <message>
            <source>检测到 Fcitx 4（%1）；fcitx4 适配仅在 UOS V20 验证，本次使用 Fcitx 5</source>
            <translation>Fcitx 4 detected (%1); fcitx4 support is verified only on UOS V20, using Fcitx 5 this time</translation>
        </message>
        <message>
            <source>如确需使用 fcitx4，可通过 --framework fcitx4 显式选择（非 UOS 环境未验证）</source>
            <translation>If you really need fcitx4, select it explicitly with --framework fcitx4 (unverified outside UOS)</translation>
        </message>
        <message>
            <source>UOS 20 使用 fcitx4 输入法框架，请改选“自动选择”或 fcitx4</source>
            <translation>UOS 20 uses the fcitx4 input method framework; choose "Auto" or fcitx4</translation>
        </message>
        <message>
            <source>改选“自动选择”；当前环境未提供所选框架的 Rime 插件包</source>
            <translation>Choose "Auto"; no Rime plugin package for the selected framework is available in this environment</translation>
        </message>
        <message>
            <source>（UOS V20 fcitx4 用户目录）</source>
            <translation> (UOS V20 fcitx4 user directory)</translation>
        </message>
        <message>
            <source>（fcitx4 用户目录仅在 UOS V20 验证，其他环境未验证）</source>
            <translation> (fcitx4 user directory is verified only on UOS V20 and is unverified on other environments)</translation>
        </message>
        <message>
            <source>用户 Rime 目录尚不存在（安装时创建）：%1%2</source>
            <translation>Rime user directory does not exist yet (created during installation): %1%2</translation>
        </message>
        <message>
            <source>用户 Rime 目录可用：%1%2</source>
            <translation>Rime user directory is usable: %1%2</translation>
        </message>
        <message>
            <source>安装 librime-data 等 Rime 数据包</source>
            <translation>Install librime-data and other Rime data packages</translation>
        </message>
        <message>
            <source>安装 librime-data（提供 default.yaml）</source>
            <translation>Install librime-data (provides default.yaml)</translation>
        </message>
        <message>
            <source>UOS 20 默认软件源未提供 Rime Lua 插件；请使用包含随包 Rime Lua 运行库的安装包，或从可信来源手动安装与系统 librime 版本匹配的 Lua 插件</source>
            <translation>The default UOS 20 repository does not provide the Rime Lua addon; use an installation package that includes the bundled Rime Lua runtime, or manually install a Lua addon matching the system librime version from a trusted source</translation>
        </message>
        <message>
            <source>安装 libopencc2-data，或在用户目录的 xiaobai_simp.custom.yaml 中调整 simplifier/opencc_config</source>
            <translation>Install libopencc2-data, or adjust simplifier/opencc_config in xiaobai_simp.custom.yaml in the user directory</translation>
        </message>
        <message>
            <source>fcitx4 的 fcitx-remote 不提供当前输入法名称查询（不支持 -n），已跳过</source>
            <translation>fcitx4's fcitx-remote does not support querying the current input method name (-n is unsupported); skipped</translation>
        </message>
        <message>
            <source>未发现可通过软件包安装的缺失依赖；随包 Rime Lua 运行库尚未部署（见 Lua 插件）</source>
            <translation>No missing dependencies installable via packages were found; the bundled Rime Lua runtime has not been deployed yet (see Lua addon)</translation>
        </message>
        <message>
            <source>UOS 20 默认软件源未提供 Rime Lua 插件；请重新启动 t9-onboard 或运行安装器部署随包 Rime Lua 运行库</source>
            <translation>The default UOS 20 repository does not provide the Rime Lua addon; restart t9-onboard or run the installer to deploy the bundled Rime Lua runtime</translation>
        </message>
    </context>
    <context>
        <name>InstallerMain</name>
        <message>
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
        <message>
            <source>通过</source>
            <translation>Pass</translation>
        </message>
        <message>
            <source>失败</source>
            <translation>Fail</translation>
        </message>
        <message>
            <source>窗口可见</source>
            <translation>Window visible</translation>
        </message>
        <message>
            <source>窗口尺寸：%1×%2</source>
            <translation>Window size: %1×%2</translation>
        </message>
        <message>
            <source>初始页签为环境检查</source>
            <translation>Initial tab is Environment Check</translation>
        </message>
        <message>
            <source>诊断项非空（%1 项）</source>
            <translation>Diagnostics not empty (%1 items)</translation>
        </message>
        <message>
            <source>安装按钮状态与阻塞状态一致</source>
            <translation>Install button state matches blocking state</translation>
        </message>
        <message>
            <source>环境检查</source>
            <translation>Environment Check</translation>
        </message>
        <message>
            <source>诊断文本包含环境检查内容</source>
            <translation>Diagnostics text contains environment check content</translation>
        </message>
        <message>
            <source>状态栏显示检查结果</source>
            <translation>Status bar shows the check result</translation>
        </message>
        <message>
            <source>选定框架：%1</source>
            <translation>Selected framework: %1</translation>
        </message>
        <message>
            <source>阻塞项：%1</source>
            <translation>Blocking items: %1</translation>
        </message>
        <message>
            <source>存在</source>
            <translation>Present</translation>
        </message>
        <message>
            <source>无</source>
            <translation>None</translation>
        </message>
        <message>
            <source>事务数量：%1</source>
            <translation>Transaction count: %1</translation>
        </message>
        <message>
            <source>状态栏：%1</source>
            <translation>Status bar: %1</translation>
        </message>
        <message>
            <source>切换到页签 %1</source>
            <translation>Switch to tab %1</translation>
        </message>
        <message>
            <source>越界页签被拒绝</source>
            <translation>Out-of-range tab rejected</translation>
        </message>
        <message>
            <source>截图保存：%1</source>
            <translation>Screenshot saved: %1</translation>
        </message>
        <message>
            <source>自检：%1
</source>
            <translation>Self-test: %1
</translation>
        </message>
        <message>
            <source>自检失败：%1
</source>
            <translation>Self-test failed: %1
</translation>
        </message>
        <message>
            <source>；</source>
            <translation>; </translation>
        </message>
        <message>
            <source>自检通过
</source>
            <translation>Self-test passed
</translation>
        </message>
        <message>
            <source>参数错误：%1

</source>
            <translation>Argument error: %1

</translation>
        </message>
        <message>
            <source>无法创建截图输出目录：%1
</source>
            <translation>Cannot create screenshot output directory: %1
</translation>
        </message>
        <message>
            <source>截图保存失败：%1
</source>
            <translation>Failed to save screenshot: %1
</translation>
        </message>
        <message>
            <source>截图已保存：%1（%2×%3）
</source>
            <translation>Screenshot saved: %1 (%2×%3)
</translation>
        </message>
        <message>
            <source>标题栏显示标题内容</source>
            <translation>Title bar shows title content</translation>
        </message>
        <message>
            <source>高级选项开关渲染正常（6 项）</source>
            <translation>Advanced option switches render correctly (6 items)</translation>
        </message>
        <message>
            <source>环境检查完成：</source>
            <translation>Environment check complete: </translation>
        </message>
        <message>
            <source>环境检查完成</source>
            <translation>Environment check complete</translation>
        </message>
    </context>
    <context>
        <name>InstallerWindow</name>
        <message>
            <source>环境检查</source>
            <translation>Environment Check</translation>
        </message>
        <message>
            <source>安装</source>
            <translation>Install</translation>
        </message>
        <message>
            <source>卸载与回滚</source>
            <translation>Uninstall &amp; Rollback</translation>
        </message>
        <message>
            <source>诊断日志</source>
            <translation>Diagnostics Log</translation>
        </message>
        <message>
            <source>打开控制中心</source>
            <translation>Open Control Center</translation>
        </message>
        <message>
            <source>打开小白 T9 控制中心，继续设置方案、皮肤与屏幕键盘</source>
            <translation>Open Xiaobai T9 Control Center to continue configuring schemas, skins and the on-screen keyboard</translation>
        </message>
        <message>
            <source>安装缺失依赖…</source>
            <translation>Install Missing Dependencies…</translation>
        </message>
        <message>
            <source>重新检查</source>
            <translation>Check Again</translation>
        </message>
        <message>
            <source>输入法框架</source>
            <translation>Input Method Framework</translation>
        </message>
        <message>
            <source>自动选择（推荐）</source>
            <translation>Auto (Recommended)</translation>
        </message>
        <message>
            <source>Fcitx 4</source>
            <translation>Fcitx 4</translation>
        </message>
        <message>
            <source>将执行</source>
            <translation>Will perform</translation>
        </message>
        <message>
            <source>高级选项</source>
            <translation>Advanced Options</translation>
        </message>
        <message>
            <source>方案源目录</source>
            <translation>Schema Source Directory</translation>
        </message>
        <message>
            <source>浏览…</source>
            <translation>Browse…</translation>
        </message>
        <message>
            <source>Onboard 布局</source>
            <translation>Onboard Layout</translation>
        </message>
        <message>
            <source>步骤</source>
            <translation>Steps</translation>
        </message>
        <message>
            <source>启用 Rime 方案</source>
            <translation>Enable Rime schema</translation>
        </message>
        <message>
            <source>开始安装</source>
            <translation>Start Installation</translation>
        </message>
        <message>
            <source>卸载并回滚</source>
            <translation>Uninstall &amp; Rollback</translation>
        </message>
        <message>
            <source>复制诊断信息</source>
            <translation>Copy Diagnostics</translation>
        </message>
        <message>
            <source>未知错误</source>
            <translation>Unknown error</translation>
        </message>
        <message>
            <source>环境检查失败：%1</source>
            <translation>Environment check failed: %1</translation>
        </message>
        <message>
            <source>未找到有效的方案源目录，请点击“浏览…”指定</source>
            <translation>No valid schema source directory found; click "Browse…" to specify one</translation>
        </message>
        <message>
            <source>自动查找：%1</source>
            <translation>Auto-detect: %1</translation>
        </message>
        <message>
            <source>未找到有效的 Onboard 布局资源，请点击“浏览…”指定</source>
            <translation>No valid Onboard layout resources found; click "Browse…" to specify them</translation>
        </message>
        <message>
            <source>建议：%1</source>
            <translation>Suggestion: %1</translation>
        </message>
        <message>
            <source>环境满足安装条件</source>
            <translation>Environment meets installation requirements</translation>
        </message>
        <message>
            <source>存在 %1 项阻塞，请先处理后再安装</source>
            <translation>%1 blocking item(s); resolve them before installing</translation>
        </message>
        <message>
            <source>• %1：%2</source>
            <translation>• %1: %2</translation>
        </message>
        <message>
            <source>检查尚未完成，请点击“重新检查”。</source>
            <translation>Check not completed yet; click "Check Again".</translation>
        </message>
        <message>
            <source>资源目录：%1</source>
            <translation>Resource directory: %1</translation>
        </message>
        <message>
            <source>未找到有效的 Onboard 布局资源</source>
            <translation>No valid Onboard layout resources found</translation>
        </message>
        <message>
            <source>请先完成环境检查。</source>
            <translation>Complete the environment check first.</translation>
        </message>
        <message>
            <source>尚未选定输入法框架，无法确定安装位置。</source>
            <translation>No input method framework selected yet; installation locations cannot be determined.</translation>
        </message>
        <message>
            <source>用户 Rime 目录：%1</source>
            <translation>Rime user directory: %1</translation>
        </message>
        <message>
            <source>fcitx profile：%1</source>
            <translation>fcitx profile: %1</translation>
        </message>
        <message>
            <source>Onboard 布局：%1</source>
            <translation>Onboard layout: %1</translation>
        </message>
        <message>
            <source>系统目录 /usr/share/rime-data 仅被读取，不会修改。</source>
            <translation>The system directory /usr/share/rime-data is read only and will not be modified.</translation>
        </message>
        <message>
            <source>自动检测</source>
            <translation>Auto-detect</translation>
        </message>
        <message>
            <source>未知</source>
            <translation>Unknown</translation>
        </message>
        <message>
            <source>按当前选项执行安装（会先弹出确认框）</source>
            <translation>Install with the current options (a confirmation dialog appears first)</translation>
        </message>
        <message>
            <source>环境存在阻塞项或检查未完成，无法安装</source>
            <translation>Environment has blocking items or the check is incomplete; installation is not possible</translation>
        </message>
        <message>
            <source>进入安装页</source>
            <translation>Go to Install page</translation>
        </message>
        <message>
            <source>请先完成环境检查并处理阻塞项</source>
            <translation>Complete the environment check and resolve blocking items first</translation>
        </message>
        <message>
            <source>依赖安装需要先完成环境检查</source>
            <translation>Complete the environment check before installing dependencies</translation>
        </message>
        <message>
            <source>没有缺失的依赖包</source>
            <translation>No missing dependency packages</translation>
        </message>
        <message>
            <source>无法构造依赖安装命令：%1</source>
            <translation>Cannot build dependency installation command: %1</translation>
        </message>
        <message>
            <source>将执行：%1</source>
            <translation>Will run: %1</translation>
        </message>
        <message>
            <source>环境检查尚未完成。
</source>
            <translation>Environment check is not complete yet.
</translation>
        </message>
        <message>
            <source>操作日志</source>
            <translation>Operation log</translation>
        </message>
        <message>
            <source>（本次会话尚无操作）
</source>
            <translation>(No operations in this session yet)
</translation>
        </message>
        <message>
            <source>正在检查环境…</source>
            <translation>Checking environment…</translation>
        </message>
        <message>
            <source>选择方案源目录</source>
            <translation>Select schema source directory</translation>
        </message>
        <message>
            <source>选择 Onboard 布局资源目录</source>
            <translation>Select Onboard layout resource directory</translation>
        </message>
        <message>
            <source>已复制诊断信息到剪贴板。</source>
            <translation>Diagnostics copied to clipboard.</translation>
        </message>
        <message>
            <source>未找到 t9-settings 控制中心，请先构建或安装控制中心。</source>
            <translation>t9-settings control center not found; build or install it first.</translation>
        </message>
        <message>
            <source>启动控制中心失败：%1</source>
            <translation>Failed to start the control center: %1</translation>
        </message>
        <message>
            <source>已打开控制中心。</source>
            <translation>Control center opened.</translation>
        </message>
        <message>
            <source>没有缺失的依赖包。</source>
            <translation>No missing dependency packages.</translation>
        </message>
        <message>
            <source>将安装缺失的依赖包：
%1

需要管理员授权，是否继续？</source>
            <translation>Missing dependency packages will be installed:
%1

Administrator authorization is required. Continue?</translation>
        </message>
        <message>
            <source>安装缺失依赖</source>
            <translation>Install Missing Dependencies</translation>
        </message>
        <message>
            <source>继续安装</source>
            <translation>Continue Installation</translation>
        </message>
        <message>
            <source>== 安装缺失依赖 ==
命令：%1
退出码：%2
</source>
            <translation>== Install Missing Dependencies ==
Command: %1
Exit code: %2
</translation>
        </message>
        <message>
            <source>启动失败。
</source>
            <translation>Failed to start.
</translation>
        </message>
        <message>
            <source>启动失败：%1
</source>
            <translation>Failed to start: %1
</translation>
        </message>
        <message>
            <source>执行超时（600 秒）。
</source>
            <translation>Timed out (600 seconds).
</translation>
        </message>
        <message>
            <source>标准输出：
%1
</source>
            <translation>Standard output:
%1
</translation>
        </message>
        <message>
            <source>标准错误：
%1
</source>
            <translation>Standard error:
%1
</translation>
        </message>
        <message>
            <source>缺失依赖安装完成，请重新检查环境后继续安装。</source>
            <translation>Missing dependencies installed; check the environment again and continue installing.</translation>
        </message>
        <message>
            <source>依赖安装完成</source>
            <translation>Dependencies Installed</translation>
        </message>
        <message>
            <source>请重新检查环境后继续安装。</source>
            <translation>Check the environment again and continue installing.</translation>
        </message>
        <message>
            <source>依赖安装失败：%1</source>
            <translation>Dependency installation failed: %1</translation>
        </message>
        <message>
            <source>依赖安装失败</source>
            <translation>Dependency Installation Failed</translation>
        </message>
        <message>
            <source>请查看“诊断日志”页了解详情。</source>
            <translation>See the "Diagnostics Log" page for details.</translation>
        </message>
        <message>
            <source>环境检查存在 %1 项阻塞，无法安装；请先在“环境检查”页处理。</source>
            <translation>The environment check has %1 blocking item(s); resolve them on the "Environment Check" page first.</translation>
        </message>
        <message>
            <source>无法开始安装：%1</source>
            <translation>Cannot start installation: %1</translation>
        </message>
        <message>
            <source>将按当前选项完成安装：
%1

目标目录：%2

不会修改 /usr/share/rime-data。</source>
            <translation>Installation will proceed with the current options:
%1

Target directories: %2

/usr/share/rime-data will not be modified.</translation>
        </message>
        <message>
            <source>确认安装</source>
            <translation>Confirm Installation</translation>
        </message>
        <message>
            <source>安装完成：事务 %1。</source>
            <translation>Installation complete: transaction %1.</translation>
        </message>
        <message>
            <source>安装完成</source>
            <translation>Installation Complete</translation>
        </message>
        <message>
            <source>事务 %1 已提交。
可在控制中心继续设置小白 T9。</source>
            <translation>Transaction %1 committed.
Continue configuring Xiaobai T9 in the Control Center.</translation>
        </message>
        <message>
            <source>安装失败：%1</source>
            <translation>Installation failed: %1</translation>
        </message>
        <message>
            <source>安装失败</source>
            <translation>Installation Failed</translation>
        </message>
        <message>
            <source>请先选择要恢复的安装事务。</source>
            <translation>Select an installation transaction to restore first.</translation>
        </message>
        <message>
            <source>所选事务缺少有效 ID。</source>
            <translation>The selected transaction lacks a valid ID.</translation>
        </message>
        <message>
            <source>确认卸载与回滚</source>
            <translation>Confirm Uninstall &amp; Rollback</translation>
        </message>
        <message>
            <source>
错误信息：%1</source>
            <translation>
Error: %1</translation>
        </message>
        <message>
            <source>卸载/回滚完成：已恢复 %1 个事务。</source>
            <translation>Uninstall/rollback complete: %1 transaction(s) restored.</translation>
        </message>
        <message>
            <source>卸载/回滚完成</source>
            <translation>Uninstall/Rollback Complete</translation>
        </message>
        <message>
            <source>已恢复 %1 个事务。</source>
            <translation>%1 transaction(s) restored.</translation>
        </message>
        <message>
            <source>卸载/回滚失败：%1</source>
            <translation>Uninstall/rollback failed: %1</translation>
        </message>
        <message>
            <source>卸载/回滚失败</source>
            <translation>Uninstall/Rollback Failed</translation>
        </message>
        <message>
            <source>安装器页面</source>
            <translation>Installer pages</translation>
        </message>
        <message>
            <source>状态栏</source>
            <translation>Status bar</translation>
        </message>
        <message>
            <source>环境检查结果</source>
            <translation>Environment check results</translation>
        </message>
        <message>
            <source>选择安装时使用的 fcitx 输入法框架</source>
            <translation>Select the fcitx input method framework to use during installation</translation>
        </message>
        <message>
            <source>展开或收起高级安装选项</source>
            <translation>Expand or collapse advanced installation options</translation>
        </message>
        <message>
            <source>安装事务列表</source>
            <translation>Installation transaction list</translation>
        </message>
        <message>
            <source>安装事务列表为空</source>
            <translation>Installation transaction list is empty</translation>
        </message>
        <message>
            <source>诊断日志内容</source>
            <translation>Diagnostic log contents</translation>
        </message>
        <message>
            <source>%1，%2：%3</source>
            <translation>%1, %2: %3</translation>
        </message>
        <message>
            <source>%1 个文件</source>
            <translation>%1 file(s)</translation>
        </message>
        <message>
            <source>失败</source>
            <translation>Failed</translation>
        </message>
        <message>
            <source>成功或提示</source>
            <translation>Success or hint</translation>
        </message>
        <message>
            <source>检查输入法框架、系统依赖与安装资源</source>
            <translation>Check input method framework, system dependencies, and installation resources</translation>
        </message>
        <message>
            <source>下一步</source>
            <translation>Next</translation>
        </message>
        <message>
            <source>配置输入法并启用方案</source>
            <translation>Configure input method and enable schema</translation>
        </message>
        <message>
            <source>首次部署 Rime</source>
            <translation>Initial Rime deployment</translation>
        </message>
        <message>
            <source>重载输入法</source>
            <translation>Reload input method</translation>
        </message>
        <message>
            <source>安装屏幕键盘布局</source>
            <translation>Install on-screen keyboard layout</translation>
        </message>
        <message>
            <source>覆盖安装前备份</source>
            <translation>Back up before overwriting</translation>
        </message>
        <message>
            <source>选择一次安装事务进行卸载与回滚</source>
            <translation>Select an installation transaction to uninstall and roll back</translation>
        </message>
        <message>
            <source>排查问题时可复制给协助人员</source>
            <translation>Copy this for support when troubleshooting</translation>
        </message>
        <message>
            <source>环境检查完成：</source>
            <translation>Environment check complete: </translation>
        </message>
        <message>
            <source>存在 %1 项阻塞</source>
            <translation>%1 blocking issues</translation>
        </message>
        <message>
            <source>可以安装（%1 项提醒）</source>
            <translation>Ready to install (%1 warnings)</translation>
        </message>
        <message>
            <source>可以安装</source>
            <translation>Ready to install</translation>
        </message>
        <message>
            <source>通过 %1 · 提醒 %2 · 阻塞 %3</source>
            <translation>Passed %1 · Warnings %2 · Blocking %3</translation>
        </message>
        <message>
            <source>通过 %1 项</source>
            <translation>%1 passed</translation>
        </message>
        <message>
            <source>安装到当前用户目录</source>
            <translation>Install to current user directory</translation>
        </message>
        <message>
            <source>存在 %1 项阻塞，请先在“环境检查”页处理。</source>
            <translation>%1 blocking issues; resolve them on the Environment Check tab first.</translation>
        </message>
        <message>
            <source>• 启用方案 %1</source>
            <translation>• Enable schema %1</translation>
        </message>
        <message>
            <source>• 配置 %1 并启用小白 T9</source>
            <translation>• Configure %1 and enable Xiaobai T9</translation>
        </message>
        <message>
            <source>• 首次部署 Rime</source>
            <translation>• Initial Rime deployment</translation>
        </message>
        <message>
            <source>• 重载输入法</source>
            <translation>• Reload input method</translation>
        </message>
        <message>
            <source>• 安装屏幕键盘布局</source>
            <translation>• Install on-screen keyboard layout</translation>
        </message>
        <message>
            <source>• 覆盖前备份</source>
            <translation>• Back up before overwriting</translation>
        </message>
        <message>
            <source>未选择安装步骤。</source>
            <translation>No installation steps selected.</translation>
        </message>
        <message>
            <source>环境检查尚未完成</source>
            <translation>Environment check not complete</translation>
        </message>
        <message>
            <source>没有可回滚的安装事务</source>
            <translation>No installation transactions to roll back</translation>
        </message>
        <message>
            <source>选择要回滚的安装事务</source>
            <translation>Select a transaction to roll back</translation>
        </message>
        <message>
            <source>回滚前会先备份当前状态</source>
            <translation>Current state is backed up before rollback</translation>
        </message>
        <message>
            <source>正在安装缺失依赖…</source>
            <translation>Installing missing dependencies…</translation>
        </message>
        <message>
            <source>正在安装…</source>
            <translation>Installing…</translation>
        </message>
        <message>
            <source>确认回滚事务 %1？
将删除新增文件并恢复被覆盖文件。</source>
            <translation>Roll back transaction %1?
Added files will be removed and overwritten files restored.</translation>
        </message>
        <message>
            <source>正在回滚…</source>
            <translation>Rolling back…</translation>
        </message>
        <message>
            <source>检查输入法框架、系统依赖与安装资源；没有阻塞项即可安装。</source>
            <translation>Check the input method framework, system dependencies and installation resources; installation is available when nothing is blocking.</translation>
        </message>
        <message>
            <source>下一步：安装</source>
            <translation>Next: Install</translation>
        </message>
        <message>
            <source>安装或升级 T9 方案、fcitx 配置与 Onboard 布局；改动记录为事务，可在“卸载与回滚”中还原。</source>
            <translation>Install or upgrade the T9 schema, fcitx configuration and Onboard layout; changes are recorded as transactions and can be restored in "Uninstall &amp; Rollback".</translation>
        </message>
        <message>
            <source>配置 fcitx profile 并启用方案</source>
            <translation>Configure fcitx profile and enable schema</translation>
        </message>
        <message>
            <source>执行首次 Rime 部署</source>
            <translation>Run the initial Rime deployment</translation>
        </message>
        <message>
            <source>部署后重载输入法</source>
            <translation>Reload the input method after deployment</translation>
        </message>
        <message>
            <source>安装 Onboard T9 屏幕键盘布局</source>
            <translation>Install the Onboard T9 on-screen keyboard layout</translation>
        </message>
        <message>
            <source>覆盖安装（先备份冲突文件）</source>
            <translation>Overwrite installation (back up conflicting files first)</translation>
        </message>
        <message>
            <source>选择一次安装事务，删除其新增文件并恢复被覆盖的文件。</source>
            <translation>Select an installation transaction to remove its added files and restore overwritten files.</translation>
        </message>
        <message>
            <source>完整环境检查报告与本次操作日志，排查问题时可复制给协助人员。</source>
            <translation>Full environment check report and this session's operation log; copy it for whoever is helping you troubleshoot.</translation>
        </message>
        <message>
            <source>环境检查完成：通过 %1 项，提醒 %2 项，阻塞 %3 项，信息 %4 项。</source>
            <translation>Environment check complete: %1 passed, %2 warnings, %3 blocking, %4 info.</translation>
        </message>
        <message>
            <source> 环境满足安装条件，可前往“安装”页开始。</source>
            <translation> Environment meets installation requirements; continue on the "Install" page.</translation>
        </message>
        <message>
            <source> 请先处理阻塞项后再安装。</source>
            <translation> Resolve blocking items before installing.</translation>
        </message>
        <message>
            <source>共 %1 项：通过 %2 · 提醒 %3 · 阻塞 %4 · 信息 %5</source>
            <translation>%1 item(s): pass %2 · warning %3 · blocked %4 · info %5</translation>
        </message>
        <message>
            <source>存在 %1 项阻塞，请先到“环境检查”页处理并重新检查。</source>
            <translation>%1 blocking item(s); resolve them on the "Environment Check" page and check again.</translation>
        </message>
        <message>
            <source>• 启用 Rime 方案：%1</source>
            <translation>• Enable Rime schema: %1</translation>
        </message>
        <message>
            <source>• 配置 %1 用户 profile 并启用小白 T9</source>
            <translation>• Configure %1 user profile and enable Xiaobai T9</translation>
        </message>
        <message>
            <source>• 执行首次 Rime 部署</source>
            <translation>• Run the initial Rime deployment</translation>
        </message>
        <message>
            <source>• 部署后重载输入法</source>
            <translation>• Reload the input method after deployment</translation>
        </message>
        <message>
            <source>• 安装 Onboard T9 屏幕键盘布局</source>
            <translation>• Install the Onboard T9 on-screen keyboard layout</translation>
        </message>
        <message>
            <source>• 覆盖安装前先备份已有文件</source>
            <translation>• Back up existing files before overwriting</translation>
        </message>
        <message>
            <source>未选择任何安装步骤。</source>
            <translation>No installation steps selected.</translation>
        </message>
        <message>
            <source>环境检查尚未完成。</source>
            <translation>Environment check is not complete yet.</translation>
        </message>
        <message>
            <source>没有可恢复的安装事务。完成一次安装后可在此回滚。</source>
            <translation>No installation transactions to restore. Rollback is available after an installation.</translation>
        </message>
        <message>
            <source>请选择一个安装事务。</source>
            <translation>Select an installation transaction.</translation>
        </message>
        <message>
            <source>将恢复事务 %1：删除新增文件、还原被覆盖文件；回滚前先备份当前状态，完成后重新部署 Rime 并重载输入法。</source>
            <translation>Transaction %1 will be restored: added files removed, overwritten files restored; the current state is backed up first, then Rime is redeployed and the input method reloaded.</translation>
        </message>
        <message>
            <source>正在请求管理员授权并安装缺失依赖，请稍候…</source>
            <translation>Requesting administrator authorization to install missing dependencies; please wait…</translation>
        </message>
        <message>
            <source>正在执行安装（写入用户目录、部署 Rime、重载输入法），请稍候…</source>
            <translation>Installing (writing user directories, deploying Rime, reloading the input method); please wait…</translation>
        </message>
        <message>
            <source>确认回滚事务 %1？

将删除该事务新增的文件，并恢复被覆盖的文件。</source>
            <translation>Roll back transaction %1?

The files added by this transaction will be deleted, and overwritten files restored.</translation>
        </message>
        <message>
            <source>正在恢复安装事务（用户目录回滚、重新部署、重载输入法），请稍候…</source>
            <translation>Restoring the installation transaction (rolling back user directories, redeploying, reloading the input method); please wait…</translation>
        </message>
    </context>
</TS>
