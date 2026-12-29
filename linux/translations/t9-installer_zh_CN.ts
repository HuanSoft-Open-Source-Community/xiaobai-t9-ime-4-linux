<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="zh_CN">
    <context>
        <name>AppIdentity</name>
        <message>
            <source>小白 T9 一键部署安装工具</source>
            <translation>小白 T9 一键部署安装工具</translation>
        </message>
        <message>
            <source>小白 T9 控制中心</source>
            <translation>小白 T9 控制中心</translation>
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
            <translation>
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
  --page &lt;0..3&gt;                     截图页面：0 环境检查、1 安装选项、2 卸载/回滚、3 诊断
  --transaction &lt;ID&gt;                指定要回滚的安装事务 ID

说明：
  - 所有写入仅限当前用户的 XDG 目录与用户 Rime 目录；绝不修改 /usr/share/rime-data。
  - 方案启用通过用户 Rime 目录的 default.custom.yaml（patch/schema_list/+）完成。
  - 依赖安装通过 pkexec 调用系统包管理器，需用户在授权对话框中确认。
  - fcitx4（UOS 20）与 fcitx5（Deepin 25）均已支持。</translation>
        </message>
        <message>
            <source>t9-installer %1（%2）</source>
            <translation>t9-installer %1（%2）</translation>
        </message>
        <message>
            <source>（GUI）</source>
            <translation>（GUI）</translation>
        </message>
        <message>
            <source>内部错误：options 为空</source>
            <translation>内部错误：options 为空</translation>
        </message>
        <message>
            <source>只能指定一个操作模式（冲突选项：%1，已指定：%2）</source>
            <translation>只能指定一个操作模式（冲突选项：%1，已指定：%2）</translation>
        </message>
        <message>
            <source>选项 %1 缺少参数</source>
            <translation>选项 %1 缺少参数</translation>
        </message>
        <message>
            <source>选项 %1 的参数不能为空</source>
            <translation>选项 %1 的参数不能为空</translation>
        </message>
        <message>
            <source>--lang 仅支持 auto、zh_CN 或 en_US：%1</source>
            <translation>--lang 仅支持 auto、zh_CN 或 en_US：%1</translation>
        </message>
        <message>
            <source>只能指定一个操作模式（冲突选项：--screenshot，已指定：%1）</source>
            <translation>只能指定一个操作模式（冲突选项：--screenshot，已指定：%1）</translation>
        </message>
        <message>
            <source>--page 必须是 0 到 3 之间的整数：%1</source>
            <translation>--page 必须是 0 到 3 之间的整数：%1</translation>
        </message>
        <message>
            <source>未知选项：%1（使用 --help 查看用法）</source>
            <translation>未知选项：%1（使用 --help 查看用法）</translation>
        </message>
        <message>
            <source>--framework 仅支持 auto、fcitx5 或 fcitx4：%1</source>
            <translation>--framework 仅支持 auto、fcitx5 或 fcitx4：%1</translation>
        </message>
        <message>
            <source>--json 只能与 --check、--install、--uninstall、--deps-plan 或 --install-deps 一起使用</source>
            <translation>--json 只能与 --check、--install、--uninstall、--deps-plan 或 --install-deps 一起使用</translation>
        </message>
        <message>
            <source>--yes 只能与 --install、--uninstall 或 --install-deps 一起使用</source>
            <translation>--yes 只能与 --install、--uninstall 或 --install-deps 一起使用</translation>
        </message>
        <message>
            <source>非交互模式 %1 必须显式追加 --yes，以确认会写入用户目录</source>
            <translation>非交互模式 %1 必须显式追加 --yes，以确认会写入用户目录</translation>
        </message>
        <message>
            <source>--transaction 只能与 --uninstall 一起使用</source>
            <translation>--transaction 只能与 --uninstall 一起使用</translation>
        </message>
        <message>
            <source>--page 只能与 --screenshot 一起使用</source>
            <translation>--page 只能与 --screenshot 一起使用</translation>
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
            <translation>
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
  - fcitx4 在 UOS V20 验证（默认输入法框架）；其他环境的 fcitx4 仅保留检测与适配。</translation>
        </message>
    </context>
    <context>
        <name>InstallerCore</name>
        <message>
            <source>是</source>
            <translation>是</translation>
        </message>
        <message>
            <source>否</source>
            <translation>否</translation>
        </message>
        <message>
            <source>不是普通文件：%1</source>
            <translation>不是普通文件：%1</translation>
        </message>
        <message>
            <source>文件过大（超过 %1 字节）：%2</source>
            <translation>文件过大（超过 %1 字节）：%2</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 的 schema 不合法：%1</source>
            <translation>方案清单 manifest.json 的 schema 不合法：%1</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 的 files 必须是数组</source>
            <translation>方案清单 manifest.json 的 files 必须是数组</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 的 files 不能为空</source>
            <translation>方案清单 manifest.json 的 files 不能为空</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 的 files 只能包含字符串</source>
            <translation>方案清单 manifest.json 的 files 只能包含字符串</translation>
        </message>
        <message>
            <source>方案文件不能是符号链接：%1</source>
            <translation>方案文件不能是符号链接：%1</translation>
        </message>
        <message>
            <source>通过</source>
            <translation>通过</translation>
        </message>
        <message>
            <source>提醒</source>
            <translation>提醒</translation>
        </message>
        <message>
            <source>阻塞</source>
            <translation>阻塞</translation>
        </message>
        <message>
            <source>信息</source>
            <translation>信息</translation>
        </message>
        <message>
            <source>方案源目录为空</source>
            <translation>方案源目录为空</translation>
        </message>
        <message>
            <source>方案源目录不存在：%1</source>
            <translation>方案源目录不存在：%1</translation>
        </message>
        <message>
            <source>方案源目录缺少有效的 manifest.json：%1</source>
            <translation>方案源目录缺少有效的 manifest.json：%1</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 过大：%1</source>
            <translation>方案清单 manifest.json 过大：%1</translation>
        </message>
        <message>
            <source>无法读取方案清单：%1（%2）</source>
            <translation>无法读取方案清单：%1（%2）</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 不是有效 JSON 对象：%1</source>
            <translation>方案清单 manifest.json 不是有效 JSON 对象：%1</translation>
        </message>
        <message>
            <source>方案清单 manifest.json 中的文件路径不合法：%1</source>
            <translation>方案清单 manifest.json 中的文件路径不合法：%1</translation>
        </message>
        <message>
            <source>方案清单列出的文件缺失：%1</source>
            <translation>方案清单列出的文件缺失：%1</translation>
        </message>
        <message>
            <source>方案清单未列出主方案文件 %1（schema：%2）</source>
            <translation>方案清单未列出主方案文件 %1（schema：%2）</translation>
        </message>
        <message>
            <source>Onboard 布局资源目录为空</source>
            <translation>Onboard 布局资源目录为空</translation>
        </message>
        <message>
            <source>Onboard 布局资源目录不存在：%1</source>
            <translation>Onboard 布局资源目录不存在：%1</translation>
        </message>
        <message>
            <source>Onboard 布局资源不能是符号链接：%1</source>
            <translation>Onboard 布局资源不能是符号链接：%1</translation>
        </message>
        <message>
            <source>Onboard 布局资源缺少文件：%1（需要 %2 与配套 %3）</source>
            <translation>Onboard 布局资源缺少文件：%1（需要 %2 与配套 %3）</translation>
        </message>
        <message>
            <source>未配置方案目录</source>
            <translation>未配置方案目录</translation>
        </message>
        <message>
            <source>未找到有效的方案目录（已搜索 %1 个候选路径）；首个无效候选 %2：%3</source>
            <translation>未找到有效的方案目录（已搜索 %1 个候选路径）；首个无效候选 %2：%3</translation>
        </message>
        <message>
            <source>未配置 Onboard 布局资源目录</source>
            <translation>未配置 Onboard 布局资源目录</translation>
        </message>
        <message>
            <source>未找到有效的 Onboard 布局资源目录（已搜索 %1 个候选路径）；首个无效候选 %2：%3</source>
            <translation>未找到有效的 Onboard 布局资源目录（已搜索 %1 个候选路径）；首个无效候选 %2：%3</translation>
        </message>
        <message>
            <source>：</source>
            <translation>：</translation>
        </message>
        <message>
            <source>（%1）</source>
            <translation>（%1）</translation>
        </message>
        <message>
            <source>未知发行版</source>
            <translation>未知发行版</translation>
        </message>
        <message>
            <source>运行环境</source>
            <translation>运行环境</translation>
        </message>
        <message>
            <source>系统信息</source>
            <translation>系统信息</translation>
        </message>
        <message>
            <source>系统：%1；内核：%2；架构：%3；glibc：%4；Qt %5（运行时 %6）/ DTK %7（%8）</source>
            <translation>系统：%1；内核：%2；架构：%3；glibc：%4；Qt %5（运行时 %6）/ DTK %7（%8）</translation>
        </message>
        <message>
            <source>未知</source>
            <translation>未知</translation>
        </message>
        <message>
            <source>glibc 版本</source>
            <translation>glibc 版本</translation>
        </message>
        <message>
            <source>glibc 版本 %1 低于 2.28；当前构建仅在 Deepin 25（glibc 2.36+）实际验证</source>
            <translation>glibc 版本 %1 低于 2.28；当前构建仅在 Deepin 25（glibc 2.36+）实际验证</translation>
        </message>
        <message>
            <source>旧环境需自行验证兼容性后再安装</source>
            <translation>旧环境需自行验证兼容性后再安装</translation>
        </message>
        <message>
            <source>（fcitx4 适配仅完成代码级设计与检测，尚未在真机验证）</source>
            <translation>（fcitx4 适配仅完成代码级设计与检测，尚未在真机验证）</translation>
        </message>
        <message>
            <source>输入法框架</source>
            <translation>输入法框架</translation>
        </message>
        <message>
            <source>未检测到 fcitx4 或 fcitx5 输入法框架（或缺少 Rime 插件）</source>
            <translation>未检测到 fcitx4 或 fcitx5 输入法框架（或缺少 Rime 插件）</translation>
        </message>
        <message>
            <source>安装 fcitx5 与 fcitx5-rime 后重新检查（当前仅验证 fcitx5）</source>
            <translation>安装 fcitx5 与 fcitx5-rime 后重新检查（当前仅验证 fcitx5）</translation>
        </message>
        <message>
            <source>输入法框架（%1）</source>
            <translation>输入法框架（%1）</translation>
        </message>
        <message>
            <source>未找到 %1 可执行文件</source>
            <translation>未找到 %1 可执行文件</translation>
        </message>
        <message>
            <source>安装 %1 与 %2</source>
            <translation>安装 %1 与 %2</translation>
        </message>
        <message>
            <source>已找到 %1，但缺少 Rime 插件配置：%2</source>
            <translation>已找到 %1，但缺少 Rime 插件配置：%2</translation>
        </message>
        <message>
            <source>未找到 addon/inputmethod 配置</source>
            <translation>未找到 addon/inputmethod 配置</translation>
        </message>
        <message>
            <source>安装 %1</source>
            <translation>安装 %1</translation>
        </message>
        <message>
            <source>已安装并具备 Rime 插件（%1），但守护进程未运行；安装时将跳过重载输入法</source>
            <translation>已安装并具备 Rime 插件（%1），但守护进程未运行；安装时将跳过重载输入法</translation>
        </message>
        <message>
            <source>启动 %1（例如 `%1 -d`）或注销重新登录后再部署/重载</source>
            <translation>启动 %1（例如 `%1 -d`）或注销重新登录后再部署/重载</translation>
        </message>
        <message>
            <source>已安装并运行；Rime 插件：%1；控制工具：%2</source>
            <translation>已安装并运行；Rime 插件：%1；控制工具：%2</translation>
        </message>
        <message>
            <source>未找到</source>
            <translation>未找到</translation>
        </message>
        <message>
            <source>检测到 Fcitx 4（%1）；当前优先使用 Fcitx 5</source>
            <translation>检测到 Fcitx 4（%1）；当前优先使用 Fcitx 5</translation>
        </message>
        <message>
            <source>如确需使用 fcitx4，可通过 --framework fcitx4 显式选择</source>
            <translation>如确需使用 fcitx4，可通过 --framework fcitx4 显式选择</translation>
        </message>
        <message>
            <source>检测到 Fcitx 5（%1），但当前自动选择 Fcitx 4；未使用</source>
            <translation>检测到 Fcitx 5（%1），但当前自动选择 Fcitx 4；未使用</translation>
        </message>
        <message>
            <source>所选输入法框架</source>
            <translation>所选输入法框架</translation>
        </message>
        <message>
            <source>已指定 %1，但检测到的可用框架是 %2</source>
            <translation>已指定 %1，但检测到的可用框架是 %2</translation>
        </message>
        <message>
            <source>改选“自动选择”，或先安装 %1 与 %2</source>
            <translation>改选“自动选择”，或先安装 %1 与 %2</translation>
        </message>
        <message>
            <source>（fcitx4 用户目录为设计适配，未验证）</source>
            <translation>（fcitx4 用户目录为设计适配，未验证）</translation>
        </message>
        <message>
            <source>Rime 方案</source>
            <translation>Rime 方案</translation>
        </message>
        <message>
            <source>Rime 用户目录</source>
            <translation>Rime 用户目录</translation>
        </message>
        <message>
            <source>用户 Rime 目录不可写：%1</source>
            <translation>用户 Rime 目录不可写：%1</translation>
        </message>
        <message>
            <source>检查目录权限后重试</source>
            <translation>检查目录权限后重试</translation>
        </message>
        <message>
            <source>用户 Rime 目录尚不存在（安装时创建）：%1</source>
            <translation>用户 Rime 目录尚不存在（安装时创建）：%1</translation>
        </message>
        <message>
            <source>无需处理，安装器会自动创建</source>
            <translation>无需处理，安装器会自动创建</translation>
        </message>
        <message>
            <source>用户 Rime 目录可用：%1</source>
            <translation>用户 Rime 目录可用：%1</translation>
        </message>
        <message>
            <source>Rime 共享数据</source>
            <translation>Rime 共享数据</translation>
        </message>
        <message>
            <source>未找到 Rime 共享数据目录（/usr/share/rime-data 等）</source>
            <translation>未找到 Rime 共享数据目录（/usr/share/rime-data 等）</translation>
        </message>
        <message>
            <source>安装 rime-prelude 等 Rime 数据包</source>
            <translation>安装 rime-prelude 等 Rime 数据包</translation>
        </message>
        <message>
            <source>共享数据目录缺少 default.yaml：%1</source>
            <translation>共享数据目录缺少 default.yaml：%1</translation>
        </message>
        <message>
            <source>、</source>
            <translation>、</translation>
        </message>
        <message>
            <source>安装 rime-prelude（提供 default.yaml）</source>
            <translation>安装 rime-prelude（提供 default.yaml）</translation>
        </message>
        <message>
            <source>共享数据目录：%1（default.yaml 存在，安装器不会修改它）</source>
            <translation>共享数据目录：%1（default.yaml 存在，安装器不会修改它）</translation>
        </message>
        <message>
            <source>已找到：%1</source>
            <translation>已找到：%1</translation>
        </message>
        <message>
            <source>未找到 rime_deployer</source>
            <translation>未找到 rime_deployer</translation>
        </message>
        <message>
            <source>安装 librime-bin（提供 rime_deployer）</source>
            <translation>安装 librime-bin（提供 rime_deployer）</translation>
        </message>
        <message>
            <source>librime 运行库</source>
            <translation>librime 运行库</translation>
        </message>
        <message>
            <source>librime 运行库：%1%2</source>
            <translation>librime 运行库：%1%2</translation>
        </message>
        <message>
            <source>未找到 librime 运行库（librime.so.1）</source>
            <translation>未找到 librime 运行库（librime.so.1）</translation>
        </message>
        <message>
            <source>安装 librime1；否则 rime_deployer 可能无法运行</source>
            <translation>安装 librime1；否则 rime_deployer 可能无法运行</translation>
        </message>
        <message>
            <source>Lua 插件</source>
            <translation>Lua 插件</translation>
        </message>
        <message>
            <source>已发现 Lua 插件（插件目录：%1）</source>
            <translation>已发现 Lua 插件（插件目录：%1）</translation>
        </message>
        <message>
            <source>未发现 librime Lua 插件（emoji、学习记录与编码提示依赖 Lua）</source>
            <translation>未发现 librime Lua 插件（emoji、学习记录与编码提示依赖 Lua）</translation>
        </message>
        <message>
            <source>OpenCC 简繁转换</source>
            <translation>OpenCC 简繁转换</translation>
        </message>
        <message>
            <source>OpenCC 配置：%1</source>
            <translation>OpenCC 配置：%1</translation>
        </message>
        <message>
            <source>未找到 /usr/share/opencc/t2s.json（方案 simplifier 需要 OpenCC 配置）</source>
            <translation>未找到 /usr/share/opencc/t2s.json（方案 simplifier 需要 OpenCC 配置）</translation>
        </message>
        <message>
            <source>安装 libopencc-data，或在用户目录的 xiaobai_simp.custom.yaml 中调整 simplifier/opencc_config</source>
            <translation>安装 libopencc-data，或在用户目录的 xiaobai_simp.custom.yaml 中调整 simplifier/opencc_config</translation>
        </message>
        <message>
            <source>方案源文件</source>
            <translation>方案源文件</translation>
        </message>
        <message>
            <source>未找到方案源目录</source>
            <translation>未找到方案源目录</translation>
        </message>
        <message>
            <source>使用 --scheme-dir 指定含 manifest.json 的方案目录，或安装 t9linux 方案资源到 share/t9linux/scheme</source>
            <translation>使用 --scheme-dir 指定含 manifest.json 的方案目录，或安装 t9linux 方案资源到 share/t9linux/scheme</translation>
        </message>
        <message>
            <source>修复方案目录后重新检查</source>
            <translation>修复方案目录后重新检查</translation>
        </message>
        <message>
            <source>方案目录：%1（schema：%2，版本：%3，文件数：%4）</source>
            <translation>方案目录：%1（schema：%2，版本：%3，文件数：%4）</translation>
        </message>
        <message>
            <source>未标注</source>
            <translation>未标注</translation>
        </message>
        <message>
            <source>方案启用状态</source>
            <translation>方案启用状态</translation>
        </message>
        <message>
            <source>无法读取用户 custom patch：%1（%2）</source>
            <translation>无法读取用户 custom patch：%1（%2）</translation>
        </message>
        <message>
            <source>检查文件权限后重试</source>
            <translation>检查文件权限后重试</translation>
        </message>
        <message>
            <source>方案 %1 已启用（%2）</source>
            <translation>方案 %1 已启用（%2）</translation>
        </message>
        <message>
            <source>现有 %1 无法安全合并：%2</source>
            <translation>现有 %1 无法安全合并：%2</translation>
        </message>
        <message>
            <source>手动修复该文件（需为 flow mapping 的 patch 块）后重试</source>
            <translation>手动修复该文件（需为 flow mapping 的 patch 块）后重试</translation>
        </message>
        <message>
            <source>Onboard 键盘</source>
            <translation>Onboard 键盘</translation>
        </message>
        <message>
            <source>Onboard 虚拟键盘</source>
            <translation>Onboard 虚拟键盘</translation>
        </message>
        <message>
            <source>已安装：%1</source>
            <translation>已安装：%1</translation>
        </message>
        <message>
            <source>未安装 Onboard（可选；不安装则跳过屏幕键盘布局）</source>
            <translation>未安装 Onboard（可选；不安装则跳过屏幕键盘布局）</translation>
        </message>
        <message>
            <source>安装 onboard 后可在控制中心启动 T9 屏幕键盘</source>
            <translation>安装 onboard 后可在控制中心启动 T9 屏幕键盘</translation>
        </message>
        <message>
            <source>T9 布局资源</source>
            <translation>T9 布局资源</translation>
        </message>
        <message>
            <source>未找到 Onboard T9 布局资源</source>
            <translation>未找到 Onboard T9 布局资源</translation>
        </message>
        <message>
            <source>使用 --resources-dir 指定含 xiaobai-t9.onboard 与 xiaobai-t9.svg 的目录，或安装 t9linux Onboard 资源到 share/t9linux/onboard</source>
            <translation>使用 --resources-dir 指定含 xiaobai-t9.onboard 与 xiaobai-t9.svg 的目录，或安装 t9linux Onboard 资源到 share/t9linux/onboard</translation>
        </message>
        <message>
            <source>布局资源目录：%1（xiaobai-t9.onboard + xiaobai-t9.svg）</source>
            <translation>布局资源目录：%1（xiaobai-t9.onboard + xiaobai-t9.svg）</translation>
        </message>
        <message>
            <source>Onboard 用户布局目录</source>
            <translation>Onboard 用户布局目录</translation>
        </message>
        <message>
            <source>用户布局目录不可写：%1</source>
            <translation>用户布局目录不可写：%1</translation>
        </message>
        <message>
            <source>检查目录权限；Onboard 布局安装将失败</source>
            <translation>检查目录权限；Onboard 布局安装将失败</translation>
        </message>
        <message>
            <source>用户布局目录可用：%1%2</source>
            <translation>用户布局目录可用：%1%2</translation>
        </message>
        <message>
            <source>（安装时创建）</source>
            <translation>（安装时创建）</translation>
        </message>
        <message>
            <source>T9 布局安装状态</source>
            <translation>T9 布局安装状态</translation>
        </message>
        <message>
            <source>已存在 xiaobai-t9 用户布局文件（安装时会先备份再更新）</source>
            <translation>已存在 xiaobai-t9 用户布局文件（安装时会先备份再更新）</translation>
        </message>
        <message>
            <source>尚未安装 xiaobai-t9 用户布局（安装时写入用户布局目录）</source>
            <translation>尚未安装 xiaobai-t9 用户布局（安装时写入用户布局目录）</translation>
        </message>
        <message>
            <source>当前输入法</source>
            <translation>当前输入法</translation>
        </message>
        <message>
            <source>无法读取当前输入法名称（输出为空）</source>
            <translation>无法读取当前输入法名称（输出为空）</translation>
        </message>
        <message>
            <source>当前输入法：%1</source>
            <translation>当前输入法：%1</translation>
        </message>
        <message>
            <source>无法读取当前输入法：%1</source>
            <translation>无法读取当前输入法：%1</translation>
        </message>
        <message>
            <source>输入法守护进程未运行，无法读取当前输入法</source>
            <translation>输入法守护进程未运行，无法读取当前输入法</translation>
        </message>
        <message>
            <source>依赖与事务</source>
            <translation>依赖与事务</translation>
        </message>
        <message>
            <source>安装事务</source>
            <translation>安装事务</translation>
        </message>
        <message>
            <source>尚无已提交的安装事务</source>
            <translation>尚无已提交的安装事务</translation>
        </message>
        <message>
            <source>检测到 %1 次已提交的安装事务，可在“卸载/回滚”页恢复</source>
            <translation>检测到 %1 次已提交的安装事务，可在“卸载/回滚”页恢复</translation>
        </message>
        <message>
            <source>回滚前会先备份当前状态；回滚后可重新安装</source>
            <translation>回滚前会先备份当前状态；回滚后可重新安装</translation>
        </message>
        <message>
            <source>依赖检查</source>
            <translation>依赖检查</translation>
        </message>
        <message>
            <source>未发现缺失依赖</source>
            <translation>未发现缺失依赖</translation>
        </message>
        <message>
            <source>缺少依赖：%1；建议命令：%2</source>
            <translation>缺少依赖：%1；建议命令：%2</translation>
        </message>
        <message>
            <source>可在“环境检查”页点击“安装缺失依赖…”（pkexec 会请求管理员授权），或手动执行上述命令</source>
            <translation>可在“环境检查”页点击“安装缺失依赖…”（pkexec 会请求管理员授权），或手动执行上述命令</translation>
        </message>
        <message>
            <source>缺少依赖：%1（%2）</source>
            <translation>缺少依赖：%1（%2）</translation>
        </message>
        <message>
            <source>请手动安装：%1</source>
            <translation>请手动安装：%1</translation>
        </message>
        <message>
            <source>内部错误：request 为空</source>
            <translation>内部错误：request 为空</translation>
        </message>
        <message>
            <source>环境检查存在阻塞项：%1</source>
            <translation>环境检查存在阻塞项：%1</translation>
        </message>
        <message>
            <source>未知原因</source>
            <translation>未知原因</translation>
        </message>
        <message>
            <source>；</source>
            <translation>；</translation>
        </message>
        <message>
            <source>方案源文件无效</source>
            <translation>方案源文件无效</translation>
        </message>
        <message>
            <source>未选择可用的输入法框架</source>
            <translation>未选择可用的输入法框架</translation>
        </message>
        <message>
            <source>未找到有效的 Onboard 布局资源</source>
            <translation>未找到有效的 Onboard 布局资源</translation>
        </message>
        <message>
            <source>内部错误：command 为空</source>
            <translation>内部错误：command 为空</translation>
        </message>
        <message>
            <source>没有缺失的依赖</source>
            <translation>没有缺失的依赖</translation>
        </message>
        <message>
            <source>无法构造依赖安装命令</source>
            <translation>无法构造依赖安装命令</translation>
        </message>
        <message>
            <source>小白 T9 安装器 · 环境检查
</source>
            <translation>小白 T9 安装器 · 环境检查
</translation>
        </message>
        <message>
            <source>[%1] %2 · %3：%4
</source>
            <translation>[%1] %2 · %3：%4
</translation>
        </message>
        <message>
            <source>       建议：%1
</source>
            <translation>       建议：%1
</translation>
        </message>
        <message>
            <source>—— 汇总 ——
</source>
            <translation>—— 汇总 ——
</translation>
        </message>
        <message>
            <source>共 %1 项：通过 %2，提醒 %3，阻塞 %4，信息 %5
</source>
            <translation>共 %1 项：通过 %2，提醒 %3，阻塞 %4，信息 %5
</translation>
        </message>
        <message>
            <source>选定框架：%1
</source>
            <translation>选定框架：%1
</translation>
        </message>
        <message>
            <source>无（未检测到可用框架）</source>
            <translation>无（未检测到可用框架）</translation>
        </message>
        <message>
            <source>方案目录：%1
</source>
            <translation>方案目录：%1
</translation>
        </message>
        <message>
            <source>Onboard 资源目录：%1
</source>
            <translation>Onboard 资源目录：%1
</translation>
        </message>
        <message>
            <source>缺失依赖：%1
</source>
            <translation>缺失依赖：%1
</translation>
        </message>
        <message>
            <source>无</source>
            <translation>无</translation>
        </message>
        <message>
            <source>依赖安装命令：%1
</source>
            <translation>依赖安装命令：%1
</translation>
        </message>
        <message>
            <source>依赖安装命令：无法生成（%1）
</source>
            <translation>依赖安装命令：无法生成（%1）
</translation>
        </message>
        <message>
            <source>结论：环境满足安装条件，可执行一键部署
</source>
            <translation>结论：环境满足安装条件，可执行一键部署
</translation>
        </message>
        <message>
            <source>结论：存在 %1 项阻塞，暂不能安装
</source>
            <translation>结论：存在 %1 项阻塞，暂不能安装
</translation>
        </message>
        <message>
            <source>结果：%1
</source>
            <translation>结果：%1
</translation>
        </message>
        <message>
            <source>成功</source>
            <translation>成功</translation>
        </message>
        <message>
            <source>失败</source>
            <translation>失败</translation>
        </message>
        <message>
            <source>回滚：%1
</source>
            <translation>回滚：%1
</translation>
        </message>
        <message>
            <source>已完成（用户目录已恢复安装前状态）</source>
            <translation>已完成（用户目录已恢复安装前状态）</translation>
        </message>
        <message>
            <source>未回滚（请查看错误信息并人工检查）</source>
            <translation>未回滚（请查看错误信息并人工检查）</translation>
        </message>
        <message>
            <source>事务 ID：%1
</source>
            <translation>事务 ID：%1
</translation>
        </message>
        <message>
            <source>（无）</source>
            <translation>（无）</translation>
        </message>
        <message>
            <source>框架：%1
</source>
            <translation>框架：%1
</translation>
        </message>
        <message>
            <source>Rime 用户目录：%1
</source>
            <translation>Rime 用户目录：%1
</translation>
        </message>
        <message>
            <source>fcitx 配置：%1
</source>
            <translation>fcitx 配置：%1
</translation>
        </message>
        <message>
            <source>Rime 共享数据：%1
</source>
            <translation>Rime 共享数据：%1
</translation>
        </message>
        <message>
            <source>已部署 Rime：%1
</source>
            <translation>已部署 Rime：%1
</translation>
        </message>
        <message>
            <source>已重载输入法：%1
</source>
            <translation>已重载输入法：%1
</translation>
        </message>
        <message>
            <source>写入/变更路径：
</source>
            <translation>写入/变更路径：
</translation>
        </message>
        <message>
            <source>Onboard 布局目标：
</source>
            <translation>Onboard 布局目标：
</translation>
        </message>
        <message>
            <source>警告：
</source>
            <translation>警告：
</translation>
        </message>
        <message>
            <source>错误：%1
</source>
            <translation>错误：%1
</translation>
        </message>
        <message>
            <source>== 小白 T9 一键部署安装 ==
</source>
            <translation>== 小白 T9 一键部署安装 ==
</translation>
        </message>
        <message>
            <source>方案来源：%1
</source>
            <translation>方案来源：%1
</translation>
        </message>
        <message>
            <source>目标框架：%1
</source>
            <translation>目标框架：%1
</translation>
        </message>
        <message>
            <source>选项：启用方案=%1，配置 fcitx=%2，部署 Rime=%3，重载输入法=%4，安装 Onboard 布局=%5，覆盖=%6
</source>
            <translation>选项：启用方案=%1，配置 fcitx=%2，部署 Rime=%3，重载输入法=%4，安装 Onboard 布局=%5，覆盖=%6
</translation>
        </message>
        <message>
            <source>步骤计划：
</source>
            <translation>步骤计划：
</translation>
        </message>
        <message>
            <source>== 小白 T9 卸载/回滚 ==
</source>
            <translation>== 小白 T9 卸载/回滚 ==
</translation>
        </message>
        <message>
            <source>（未指定，恢复最近一次安装事务）</source>
            <translation>（未指定，恢复最近一次安装事务）</translation>
        </message>
        <message>
            <source>恢复事务数：%1
</source>
            <translation>恢复事务数：%1
</translation>
        </message>
        <message>
            <source>重新部署 Rime：%1
</source>
            <translation>重新部署 Rime：%1
</translation>
        </message>
        <message>
            <source>重载输入法：%1
</source>
            <translation>重载输入法：%1
</translation>
        </message>
        <message>
            <source>恢复路径：
</source>
            <translation>恢复路径：
</translation>
        </message>
        <message>
            <source>非交互安装必须显式传入 --yes</source>
            <translation>非交互安装必须显式传入 --yes</translation>
        </message>
        <message>
            <source>环境检查未通过，拒绝安装：
</source>
            <translation>环境检查未通过，拒绝安装：
</translation>
        </message>
        <message>
            <source>无法构造安装请求：%1</source>
            <translation>无法构造安装请求：%1</translation>
        </message>
        <message>
            <source>非交互卸载/回滚必须显式传入 --yes</source>
            <translation>非交互卸载/回滚必须显式传入 --yes</translation>
        </message>
        <message>
            <source>== 小白 T9 依赖计划 ==
</source>
            <translation>== 小白 T9 依赖计划 ==
</translation>
        </message>
        <message>
            <source>缺失依赖：无
</source>
            <translation>缺失依赖：无
</translation>
        </message>
        <message>
            <source>建议命令：%1
</source>
            <translation>建议命令：%1
</translation>
        </message>
        <message>
            <source>说明：该命令通过 pkexec 请求管理员授权；执行需显式运行 --install-deps --yes
</source>
            <translation>说明：该命令通过 pkexec 请求管理员授权；执行需显式运行 --install-deps --yes
</translation>
        </message>
        <message>
            <source>无法生成安装命令：%1
</source>
            <translation>无法生成安装命令：%1
</translation>
        </message>
        <message>
            <source>非交互安装依赖必须显式传入 --yes</source>
            <translation>非交互安装依赖必须显式传入 --yes</translation>
        </message>
        <message>
            <source>没有缺失的依赖，无需安装。
</source>
            <translation>没有缺失的依赖，无需安装。
</translation>
        </message>
        <message>
            <source>无法构造依赖安装命令：%1</source>
            <translation>无法构造依赖安装命令：%1</translation>
        </message>
        <message>
            <source>== 小白 T9 依赖安装（pkexec）==
</source>
            <translation>== 小白 T9 依赖安装（pkexec）==
</translation>
        </message>
        <message>
            <source>命令：%1
</source>
            <translation>命令：%1
</translation>
        </message>
        <message>
            <source>标准输出：
%1
</source>
            <translation>标准输出：
%1
</translation>
        </message>
        <message>
            <source>标准错误：
%1
</source>
            <translation>标准错误：
%1
</translation>
        </message>
        <message>
            <source>系统 librime 缺少 Lua 插件，已部署随包 Rime Lua 运行库（%1，用户目录 %2）</source>
            <translation>系统 librime 缺少 Lua 插件，已部署随包 Rime Lua 运行库（%1，用户目录 %2）</translation>
        </message>
        <message>
            <source>随包 Rime Lua 运行库可用（%1），安装时将部署到用户目录 %2</source>
            <translation>随包 Rime Lua 运行库可用（%1），安装时将部署到用户目录 %2</translation>
        </message>
        <message>
            <source>安装 librime-plugin-lua，或使用包含随包 Rime Lua 运行库的安装包</source>
            <translation>安装 librime-plugin-lua，或使用包含随包 Rime Lua 运行库的安装包</translation>
        </message>
        <message>
            <source>有效方案清单：%1</source>
            <translation>有效方案清单：%1</translation>
        </message>
        <message>
            <source>安装时将追加 schema_list/+ 以启用方案</source>
            <translation>安装时将追加 schema_list/+ 以启用方案</translation>
        </message>
        <message>
            <source>方案 %1 尚未启用；安装时将按共享目录实际可用方案合并写入 %2 的有效 schema_list（不修改 /usr/share/rime-data）；%3</source>
            <translation>方案 %1 尚未启用；安装时将按共享目录实际可用方案合并写入 %2 的有效 schema_list（不修改 /usr/share/rime-data）；%3</translation>
        </message>
        <message>
            <source>安装时自动处理，也可手动在 default.custom.yaml 中编辑 schema_list</source>
            <translation>安装时自动处理，也可手动在 default.custom.yaml 中编辑 schema_list</translation>
        </message>
        <message>
            <source>安装 %1（当前环境未提供对应的 Rime 插件包）</source>
            <translation>安装 %1（当前环境未提供对应的 Rime 插件包）</translation>
        </message>
        <message>
            <source>（UOS V20 默认 fcitx4 输入法栈）</source>
            <translation>（UOS V20 默认 fcitx4 输入法栈）</translation>
        </message>
        <message>
            <source>（fcitx4 适配仅在 UOS V20 验证，其他环境未验证）</source>
            <translation>（fcitx4 适配仅在 UOS V20 验证，其他环境未验证）</translation>
        </message>
        <message>
            <source>未检测到 fcitx4 输入法框架（或缺少 Rime 插件）</source>
            <translation>未检测到 fcitx4 输入法框架（或缺少 Rime 插件）</translation>
        </message>
        <message>
            <source>安装 fcitx 与 fcitx-rime 后重新检查</source>
            <translation>安装 fcitx 与 fcitx-rime 后重新检查</translation>
        </message>
        <message>
            <source>未找到 %1 可执行文件%2</source>
            <translation>未找到 %1 可执行文件%2</translation>
        </message>
        <message>
            <source>已找到 %1，但缺少 Rime 插件配置：%2%3</source>
            <translation>已找到 %1，但缺少 Rime 插件配置：%2%3</translation>
        </message>
        <message>
            <source>当前环境未提供对应的 Rime 插件包；请手动安装与系统匹配的 Rime 插件</source>
            <translation>当前环境未提供对应的 Rime 插件包；请手动安装与系统匹配的 Rime 插件</translation>
        </message>
        <message>
            <source>已安装并具备 Rime 插件（%1），但守护进程未运行；安装时将跳过重载输入法%2</source>
            <translation>已安装并具备 Rime 插件（%1），但守护进程未运行；安装时将跳过重载输入法%2</translation>
        </message>
        <message>
            <source>已安装并运行；Rime 插件：%1；控制工具：%2%3</source>
            <translation>已安装并运行；Rime 插件：%1；控制工具：%2%3</translation>
        </message>
        <message>
            <source>检测到 Fcitx 4（%1）；fcitx4 适配仅在 UOS V20 验证，本次使用 Fcitx 5</source>
            <translation>检测到 Fcitx 4（%1）；fcitx4 适配仅在 UOS V20 验证，本次使用 Fcitx 5</translation>
        </message>
        <message>
            <source>如确需使用 fcitx4，可通过 --framework fcitx4 显式选择（非 UOS 环境未验证）</source>
            <translation>如确需使用 fcitx4，可通过 --framework fcitx4 显式选择（非 UOS 环境未验证）</translation>
        </message>
        <message>
            <source>UOS 20 使用 fcitx4 输入法框架，请改选“自动选择”或 fcitx4</source>
            <translation>UOS 20 使用 fcitx4 输入法框架，请改选“自动选择”或 fcitx4</translation>
        </message>
        <message>
            <source>改选“自动选择”；当前环境未提供所选框架的 Rime 插件包</source>
            <translation>改选“自动选择”；当前环境未提供所选框架的 Rime 插件包</translation>
        </message>
        <message>
            <source>（UOS V20 fcitx4 用户目录）</source>
            <translation>（UOS V20 fcitx4 用户目录）</translation>
        </message>
        <message>
            <source>（fcitx4 用户目录仅在 UOS V20 验证，其他环境未验证）</source>
            <translation>（fcitx4 用户目录仅在 UOS V20 验证，其他环境未验证）</translation>
        </message>
        <message>
            <source>用户 Rime 目录尚不存在（安装时创建）：%1%2</source>
            <translation>用户 Rime 目录尚不存在（安装时创建）：%1%2</translation>
        </message>
        <message>
            <source>用户 Rime 目录可用：%1%2</source>
            <translation>用户 Rime 目录可用：%1%2</translation>
        </message>
        <message>
            <source>安装 librime-data 等 Rime 数据包</source>
            <translation>安装 librime-data 等 Rime 数据包</translation>
        </message>
        <message>
            <source>安装 librime-data（提供 default.yaml）</source>
            <translation>安装 librime-data（提供 default.yaml）</translation>
        </message>
        <message>
            <source>UOS 20 默认软件源未提供 Rime Lua 插件；请使用包含随包 Rime Lua 运行库的安装包，或从可信来源手动安装与系统 librime 版本匹配的 Lua 插件</source>
            <translation>UOS 20 默认软件源未提供 Rime Lua 插件；请使用包含随包 Rime Lua 运行库的安装包，或从可信来源手动安装与系统 librime 版本匹配的 Lua 插件</translation>
        </message>
        <message>
            <source>安装 libopencc2-data，或在用户目录的 xiaobai_simp.custom.yaml 中调整 simplifier/opencc_config</source>
            <translation>安装 libopencc2-data，或在用户目录的 xiaobai_simp.custom.yaml 中调整 simplifier/opencc_config</translation>
        </message>
        <message>
            <source>fcitx4 的 fcitx-remote 不提供当前输入法名称查询（不支持 -n），已跳过</source>
            <translation>fcitx4 的 fcitx-remote 不提供当前输入法名称查询（不支持 -n），已跳过</translation>
        </message>
        <message>
            <source>未发现可通过软件包安装的缺失依赖；随包 Rime Lua 运行库尚未部署（见 Lua 插件）</source>
            <translation>未发现可通过软件包安装的缺失依赖；随包 Rime Lua 运行库尚未部署（见 Lua 插件）</translation>
        </message>
        <message>
            <source>UOS 20 默认软件源未提供 Rime Lua 插件；请重新启动 t9-onboard 或运行安装器部署随包 Rime Lua 运行库</source>
            <translation>UOS 20 默认软件源未提供 Rime Lua 插件；请重新启动 t9-onboard 或运行安装器部署随包 Rime Lua 运行库</translation>
        </message>
    </context>
    <context>
        <name>InstallerMain</name>
        <message>
            <source>%1：%2</source>
            <translation>%1：%2</translation>
        </message>
        <message>
            <source>通过</source>
            <translation>通过</translation>
        </message>
        <message>
            <source>失败</source>
            <translation>失败</translation>
        </message>
        <message>
            <source>窗口可见</source>
            <translation>窗口可见</translation>
        </message>
        <message>
            <source>窗口尺寸：%1×%2</source>
            <translation>窗口尺寸：%1×%2</translation>
        </message>
        <message>
            <source>初始页签为环境检查</source>
            <translation>初始页签为环境检查</translation>
        </message>
        <message>
            <source>诊断项非空（%1 项）</source>
            <translation>诊断项非空（%1 项）</translation>
        </message>
        <message>
            <source>安装按钮状态与阻塞状态一致</source>
            <translation>安装按钮状态与阻塞状态一致</translation>
        </message>
        <message>
            <source>环境检查</source>
            <translation>环境检查</translation>
        </message>
        <message>
            <source>诊断文本包含环境检查内容</source>
            <translation>诊断文本包含环境检查内容</translation>
        </message>
        <message>
            <source>状态栏显示检查结果</source>
            <translation>状态栏显示检查结果</translation>
        </message>
        <message>
            <source>选定框架：%1</source>
            <translation>选定框架：%1</translation>
        </message>
        <message>
            <source>阻塞项：%1</source>
            <translation>阻塞项：%1</translation>
        </message>
        <message>
            <source>存在</source>
            <translation>存在</translation>
        </message>
        <message>
            <source>无</source>
            <translation>无</translation>
        </message>
        <message>
            <source>事务数量：%1</source>
            <translation>事务数量：%1</translation>
        </message>
        <message>
            <source>状态栏：%1</source>
            <translation>状态栏：%1</translation>
        </message>
        <message>
            <source>切换到页签 %1</source>
            <translation>切换到页签 %1</translation>
        </message>
        <message>
            <source>越界页签被拒绝</source>
            <translation>越界页签被拒绝</translation>
        </message>
        <message>
            <source>截图保存：%1</source>
            <translation>截图保存：%1</translation>
        </message>
        <message>
            <source>自检：%1
</source>
            <translation>自检：%1
</translation>
        </message>
        <message>
            <source>自检失败：%1
</source>
            <translation>自检失败：%1
</translation>
        </message>
        <message>
            <source>；</source>
            <translation>；</translation>
        </message>
        <message>
            <source>自检通过
</source>
            <translation>自检通过
</translation>
        </message>
        <message>
            <source>参数错误：%1

</source>
            <translation>参数错误：%1

</translation>
        </message>
        <message>
            <source>无法创建截图输出目录：%1
</source>
            <translation>无法创建截图输出目录：%1
</translation>
        </message>
        <message>
            <source>截图保存失败：%1
</source>
            <translation>截图保存失败：%1
</translation>
        </message>
        <message>
            <source>截图已保存：%1（%2×%3）
</source>
            <translation>截图已保存：%1（%2×%3）
</translation>
        </message>
        <message>
            <source>标题栏显示标题内容</source>
            <translation>标题栏显示标题内容</translation>
        </message>
        <message>
            <source>高级选项开关渲染正常（6 项）</source>
            <translation>高级选项开关渲染正常（6 项）</translation>
        </message>
        <message>
            <source>环境检查完成：</source>
            <translation>环境检查完成：</translation>
        </message>
        <message>
            <source>环境检查完成</source>
            <translation>环境检查完成</translation>
        </message>
    </context>
    <context>
        <name>InstallerWindow</name>
        <message>
            <source>环境检查</source>
            <translation>环境检查</translation>
        </message>
        <message>
            <source>安装</source>
            <translation>安装</translation>
        </message>
        <message>
            <source>卸载与回滚</source>
            <translation>卸载与回滚</translation>
        </message>
        <message>
            <source>诊断日志</source>
            <translation>诊断日志</translation>
        </message>
        <message>
            <source>打开控制中心</source>
            <translation>打开控制中心</translation>
        </message>
        <message>
            <source>打开小白 T9 控制中心，继续设置方案、皮肤与屏幕键盘</source>
            <translation>打开小白 T9 控制中心，继续设置方案、皮肤与屏幕键盘</translation>
        </message>
        <message>
            <source>安装缺失依赖…</source>
            <translation>安装缺失依赖…</translation>
        </message>
        <message>
            <source>重新检查</source>
            <translation>重新检查</translation>
        </message>
        <message>
            <source>输入法框架</source>
            <translation>输入法框架</translation>
        </message>
        <message>
            <source>自动选择（推荐）</source>
            <translation>自动选择（推荐）</translation>
        </message>
        <message>
            <source>Fcitx 4</source>
            <translation>Fcitx 4</translation>
        </message>
        <message>
            <source>将执行</source>
            <translation>将执行</translation>
        </message>
        <message>
            <source>高级选项</source>
            <translation>高级选项</translation>
        </message>
        <message>
            <source>方案源目录</source>
            <translation>方案源目录</translation>
        </message>
        <message>
            <source>浏览…</source>
            <translation>浏览…</translation>
        </message>
        <message>
            <source>Onboard 布局</source>
            <translation>Onboard 布局</translation>
        </message>
        <message>
            <source>步骤</source>
            <translation>步骤</translation>
        </message>
        <message>
            <source>启用 Rime 方案</source>
            <translation>启用 Rime 方案</translation>
        </message>
        <message>
            <source>开始安装</source>
            <translation>开始安装</translation>
        </message>
        <message>
            <source>卸载并回滚</source>
            <translation>卸载并回滚</translation>
        </message>
        <message>
            <source>复制诊断信息</source>
            <translation>复制诊断信息</translation>
        </message>
        <message>
            <source>未知错误</source>
            <translation>未知错误</translation>
        </message>
        <message>
            <source>环境检查失败：%1</source>
            <translation>环境检查失败：%1</translation>
        </message>
        <message>
            <source>未找到有效的方案源目录，请点击“浏览…”指定</source>
            <translation>未找到有效的方案源目录，请点击“浏览…”指定</translation>
        </message>
        <message>
            <source>自动查找：%1</source>
            <translation>自动查找：%1</translation>
        </message>
        <message>
            <source>未找到有效的 Onboard 布局资源，请点击“浏览…”指定</source>
            <translation>未找到有效的 Onboard 布局资源，请点击“浏览…”指定</translation>
        </message>
        <message>
            <source>建议：%1</source>
            <translation>建议：%1</translation>
        </message>
        <message>
            <source>环境满足安装条件</source>
            <translation>环境满足安装条件</translation>
        </message>
        <message>
            <source>存在 %1 项阻塞，请先处理后再安装</source>
            <translation>存在 %1 项阻塞，请先处理后再安装</translation>
        </message>
        <message>
            <source>• %1：%2</source>
            <translation>• %1：%2</translation>
        </message>
        <message>
            <source>检查尚未完成，请点击“重新检查”。</source>
            <translation>检查尚未完成，请点击“重新检查”。</translation>
        </message>
        <message>
            <source>资源目录：%1</source>
            <translation>资源目录：%1</translation>
        </message>
        <message>
            <source>未找到有效的 Onboard 布局资源</source>
            <translation>未找到有效的 Onboard 布局资源</translation>
        </message>
        <message>
            <source>请先完成环境检查。</source>
            <translation>请先完成环境检查。</translation>
        </message>
        <message>
            <source>尚未选定输入法框架，无法确定安装位置。</source>
            <translation>尚未选定输入法框架，无法确定安装位置。</translation>
        </message>
        <message>
            <source>用户 Rime 目录：%1</source>
            <translation>用户 Rime 目录：%1</translation>
        </message>
        <message>
            <source>fcitx profile：%1</source>
            <translation>fcitx profile：%1</translation>
        </message>
        <message>
            <source>Onboard 布局：%1</source>
            <translation>Onboard 布局：%1</translation>
        </message>
        <message>
            <source>系统目录 /usr/share/rime-data 仅被读取，不会修改。</source>
            <translation>系统目录 /usr/share/rime-data 仅被读取，不会修改。</translation>
        </message>
        <message>
            <source>自动检测</source>
            <translation>自动检测</translation>
        </message>
        <message>
            <source>未知</source>
            <translation>未知</translation>
        </message>
        <message>
            <source>按当前选项执行安装（会先弹出确认框）</source>
            <translation>按当前选项执行安装（会先弹出确认框）</translation>
        </message>
        <message>
            <source>环境存在阻塞项或检查未完成，无法安装</source>
            <translation>环境存在阻塞项或检查未完成，无法安装</translation>
        </message>
        <message>
            <source>进入安装页</source>
            <translation>进入安装页</translation>
        </message>
        <message>
            <source>请先完成环境检查并处理阻塞项</source>
            <translation>请先完成环境检查并处理阻塞项</translation>
        </message>
        <message>
            <source>依赖安装需要先完成环境检查</source>
            <translation>依赖安装需要先完成环境检查</translation>
        </message>
        <message>
            <source>没有缺失的依赖包</source>
            <translation>没有缺失的依赖包</translation>
        </message>
        <message>
            <source>无法构造依赖安装命令：%1</source>
            <translation>无法构造依赖安装命令：%1</translation>
        </message>
        <message>
            <source>将执行：%1</source>
            <translation>将执行：%1</translation>
        </message>
        <message>
            <source>环境检查尚未完成。
</source>
            <translation>环境检查尚未完成。
</translation>
        </message>
        <message>
            <source>操作日志</source>
            <translation>操作日志</translation>
        </message>
        <message>
            <source>（本次会话尚无操作）
</source>
            <translation>（本次会话尚无操作）
</translation>
        </message>
        <message>
            <source>正在检查环境…</source>
            <translation>正在检查环境…</translation>
        </message>
        <message>
            <source>选择方案源目录</source>
            <translation>选择方案源目录</translation>
        </message>
        <message>
            <source>选择 Onboard 布局资源目录</source>
            <translation>选择 Onboard 布局资源目录</translation>
        </message>
        <message>
            <source>已复制诊断信息到剪贴板。</source>
            <translation>已复制诊断信息到剪贴板。</translation>
        </message>
        <message>
            <source>未找到 t9-settings 控制中心，请先构建或安装控制中心。</source>
            <translation>未找到 t9-settings 控制中心，请先构建或安装控制中心。</translation>
        </message>
        <message>
            <source>启动控制中心失败：%1</source>
            <translation>启动控制中心失败：%1</translation>
        </message>
        <message>
            <source>已打开控制中心。</source>
            <translation>已打开控制中心。</translation>
        </message>
        <message>
            <source>没有缺失的依赖包。</source>
            <translation>没有缺失的依赖包。</translation>
        </message>
        <message>
            <source>将安装缺失的依赖包：
%1

需要管理员授权，是否继续？</source>
            <translation>将安装缺失的依赖包：
%1

需要管理员授权，是否继续？</translation>
        </message>
        <message>
            <source>安装缺失依赖</source>
            <translation>安装缺失依赖</translation>
        </message>
        <message>
            <source>继续安装</source>
            <translation>继续安装</translation>
        </message>
        <message>
            <source>== 安装缺失依赖 ==
命令：%1
退出码：%2
</source>
            <translation>== 安装缺失依赖 ==
命令：%1
退出码：%2
</translation>
        </message>
        <message>
            <source>启动失败。
</source>
            <translation>启动失败。
</translation>
        </message>
        <message>
            <source>启动失败：%1
</source>
            <translation>启动失败：%1
</translation>
        </message>
        <message>
            <source>执行超时（600 秒）。
</source>
            <translation>执行超时（600 秒）。
</translation>
        </message>
        <message>
            <source>标准输出：
%1
</source>
            <translation>标准输出：
%1
</translation>
        </message>
        <message>
            <source>标准错误：
%1
</source>
            <translation>标准错误：
%1
</translation>
        </message>
        <message>
            <source>缺失依赖安装完成，请重新检查环境后继续安装。</source>
            <translation>缺失依赖安装完成，请重新检查环境后继续安装。</translation>
        </message>
        <message>
            <source>依赖安装完成</source>
            <translation>依赖安装完成</translation>
        </message>
        <message>
            <source>请重新检查环境后继续安装。</source>
            <translation>请重新检查环境后继续安装。</translation>
        </message>
        <message>
            <source>依赖安装失败：%1</source>
            <translation>依赖安装失败：%1</translation>
        </message>
        <message>
            <source>依赖安装失败</source>
            <translation>依赖安装失败</translation>
        </message>
        <message>
            <source>请查看“诊断日志”页了解详情。</source>
            <translation>请查看“诊断日志”页了解详情。</translation>
        </message>
        <message>
            <source>环境检查存在 %1 项阻塞，无法安装；请先在“环境检查”页处理。</source>
            <translation>环境检查存在 %1 项阻塞，无法安装；请先在“环境检查”页处理。</translation>
        </message>
        <message>
            <source>无法开始安装：%1</source>
            <translation>无法开始安装：%1</translation>
        </message>
        <message>
            <source>将按当前选项完成安装：
%1

目标目录：%2

不会修改 /usr/share/rime-data。</source>
            <translation>将按当前选项完成安装：
%1

目标目录：%2

不会修改 /usr/share/rime-data。</translation>
        </message>
        <message>
            <source>确认安装</source>
            <translation>确认安装</translation>
        </message>
        <message>
            <source>安装完成：事务 %1。</source>
            <translation>安装完成：事务 %1。</translation>
        </message>
        <message>
            <source>安装完成</source>
            <translation>安装完成</translation>
        </message>
        <message>
            <source>事务 %1 已提交。
可在控制中心继续设置小白 T9。</source>
            <translation>事务 %1 已提交。
可在控制中心继续设置小白 T9。</translation>
        </message>
        <message>
            <source>安装失败：%1</source>
            <translation>安装失败：%1</translation>
        </message>
        <message>
            <source>安装失败</source>
            <translation>安装失败</translation>
        </message>
        <message>
            <source>请先选择要恢复的安装事务。</source>
            <translation>请先选择要恢复的安装事务。</translation>
        </message>
        <message>
            <source>所选事务缺少有效 ID。</source>
            <translation>所选事务缺少有效 ID。</translation>
        </message>
        <message>
            <source>确认卸载与回滚</source>
            <translation>确认卸载与回滚</translation>
        </message>
        <message>
            <source>
错误信息：%1</source>
            <translation>
错误信息：%1</translation>
        </message>
        <message>
            <source>卸载/回滚完成：已恢复 %1 个事务。</source>
            <translation>卸载/回滚完成：已恢复 %1 个事务。</translation>
        </message>
        <message>
            <source>卸载/回滚完成</source>
            <translation>卸载/回滚完成</translation>
        </message>
        <message>
            <source>已恢复 %1 个事务。</source>
            <translation>已恢复 %1 个事务。</translation>
        </message>
        <message>
            <source>卸载/回滚失败：%1</source>
            <translation>卸载/回滚失败：%1</translation>
        </message>
        <message>
            <source>卸载/回滚失败</source>
            <translation>卸载/回滚失败</translation>
        </message>
        <message>
            <source>安装器页面</source>
            <translation>安装器页面</translation>
        </message>
        <message>
            <source>状态栏</source>
            <translation>状态栏</translation>
        </message>
        <message>
            <source>环境检查结果</source>
            <translation>环境检查结果</translation>
        </message>
        <message>
            <source>选择安装时使用的 fcitx 输入法框架</source>
            <translation>选择安装时使用的 fcitx 输入法框架</translation>
        </message>
        <message>
            <source>展开或收起高级安装选项</source>
            <translation>展开或收起高级安装选项</translation>
        </message>
        <message>
            <source>安装事务列表</source>
            <translation>安装事务列表</translation>
        </message>
        <message>
            <source>安装事务列表为空</source>
            <translation>安装事务列表为空</translation>
        </message>
        <message>
            <source>诊断日志内容</source>
            <translation>诊断日志内容</translation>
        </message>
        <message>
            <source>%1，%2：%3</source>
            <translation>%1，%2：%3</translation>
        </message>
        <message>
            <source>%1 个文件</source>
            <translation>%1 个文件</translation>
        </message>
        <message>
            <source>失败</source>
            <translation>失败</translation>
        </message>
        <message>
            <source>成功或提示</source>
            <translation>成功或提示</translation>
        </message>
        <message>
            <source>检查输入法框架、系统依赖与安装资源</source>
            <translation>检查输入法框架、系统依赖与安装资源</translation>
        </message>
        <message>
            <source>下一步</source>
            <translation>下一步</translation>
        </message>
        <message>
            <source>配置输入法并启用方案</source>
            <translation>配置输入法并启用方案</translation>
        </message>
        <message>
            <source>首次部署 Rime</source>
            <translation>首次部署 Rime</translation>
        </message>
        <message>
            <source>重载输入法</source>
            <translation>重载输入法</translation>
        </message>
        <message>
            <source>安装屏幕键盘布局</source>
            <translation>安装屏幕键盘布局</translation>
        </message>
        <message>
            <source>覆盖安装前备份</source>
            <translation>覆盖安装前备份</translation>
        </message>
        <message>
            <source>选择一次安装事务进行卸载与回滚</source>
            <translation>选择一次安装事务进行卸载与回滚</translation>
        </message>
        <message>
            <source>排查问题时可复制给协助人员</source>
            <translation>排查问题时可复制给协助人员</translation>
        </message>
        <message>
            <source>环境检查完成：</source>
            <translation>环境检查完成：</translation>
        </message>
        <message>
            <source>存在 %1 项阻塞</source>
            <translation>存在 %1 项阻塞</translation>
        </message>
        <message>
            <source>可以安装（%1 项提醒）</source>
            <translation>可以安装（%1 项提醒）</translation>
        </message>
        <message>
            <source>可以安装</source>
            <translation>可以安装</translation>
        </message>
        <message>
            <source>通过 %1 · 提醒 %2 · 阻塞 %3</source>
            <translation>通过 %1 · 提醒 %2 · 阻塞 %3</translation>
        </message>
        <message>
            <source>通过 %1 项</source>
            <translation>通过 %1 项</translation>
        </message>
        <message>
            <source>安装到当前用户目录</source>
            <translation>安装到当前用户目录</translation>
        </message>
        <message>
            <source>存在 %1 项阻塞，请先在“环境检查”页处理。</source>
            <translation>存在 %1 项阻塞，请先在“环境检查”页处理。</translation>
        </message>
        <message>
            <source>• 启用方案 %1</source>
            <translation>• 启用方案 %1</translation>
        </message>
        <message>
            <source>• 配置 %1 并启用小白 T9</source>
            <translation>• 配置 %1 并启用小白 T9</translation>
        </message>
        <message>
            <source>• 首次部署 Rime</source>
            <translation>• 首次部署 Rime</translation>
        </message>
        <message>
            <source>• 重载输入法</source>
            <translation>• 重载输入法</translation>
        </message>
        <message>
            <source>• 安装屏幕键盘布局</source>
            <translation>• 安装屏幕键盘布局</translation>
        </message>
        <message>
            <source>• 覆盖前备份</source>
            <translation>• 覆盖前备份</translation>
        </message>
        <message>
            <source>未选择安装步骤。</source>
            <translation>未选择安装步骤。</translation>
        </message>
        <message>
            <source>环境检查尚未完成</source>
            <translation>环境检查尚未完成</translation>
        </message>
        <message>
            <source>没有可回滚的安装事务</source>
            <translation>没有可回滚的安装事务</translation>
        </message>
        <message>
            <source>选择要回滚的安装事务</source>
            <translation>选择要回滚的安装事务</translation>
        </message>
        <message>
            <source>回滚前会先备份当前状态</source>
            <translation>回滚前会先备份当前状态</translation>
        </message>
        <message>
            <source>正在安装缺失依赖…</source>
            <translation>正在安装缺失依赖…</translation>
        </message>
        <message>
            <source>正在安装…</source>
            <translation>正在安装…</translation>
        </message>
        <message>
            <source>确认回滚事务 %1？
将删除新增文件并恢复被覆盖文件。</source>
            <translation>确认回滚事务 %1？
将删除新增文件并恢复被覆盖文件。</translation>
        </message>
        <message>
            <source>正在回滚…</source>
            <translation>正在回滚…</translation>
        </message>
        <message>
            <source>检查输入法框架、系统依赖与安装资源；没有阻塞项即可安装。</source>
            <translation>检查输入法框架、系统依赖与安装资源；没有阻塞项即可安装。</translation>
        </message>
        <message>
            <source>下一步：安装</source>
            <translation>下一步：安装</translation>
        </message>
        <message>
            <source>安装或升级 T9 方案、fcitx 配置与 Onboard 布局；改动记录为事务，可在“卸载与回滚”中还原。</source>
            <translation>安装或升级 T9 方案、fcitx 配置与 Onboard 布局；改动记录为事务，可在“卸载与回滚”中还原。</translation>
        </message>
        <message>
            <source>配置 fcitx profile 并启用方案</source>
            <translation>配置 fcitx profile 并启用方案</translation>
        </message>
        <message>
            <source>执行首次 Rime 部署</source>
            <translation>执行首次 Rime 部署</translation>
        </message>
        <message>
            <source>部署后重载输入法</source>
            <translation>部署后重载输入法</translation>
        </message>
        <message>
            <source>安装 Onboard T9 屏幕键盘布局</source>
            <translation>安装 Onboard T9 屏幕键盘布局</translation>
        </message>
        <message>
            <source>覆盖安装（先备份冲突文件）</source>
            <translation>覆盖安装（先备份冲突文件）</translation>
        </message>
        <message>
            <source>选择一次安装事务，删除其新增文件并恢复被覆盖的文件。</source>
            <translation>选择一次安装事务，删除其新增文件并恢复被覆盖的文件。</translation>
        </message>
        <message>
            <source>完整环境检查报告与本次操作日志，排查问题时可复制给协助人员。</source>
            <translation>完整环境检查报告与本次操作日志，排查问题时可复制给协助人员。</translation>
        </message>
        <message>
            <source>环境检查完成：通过 %1 项，提醒 %2 项，阻塞 %3 项，信息 %4 项。</source>
            <translation>环境检查完成：通过 %1 项，提醒 %2 项，阻塞 %3 项，信息 %4 项。</translation>
        </message>
        <message>
            <source> 环境满足安装条件，可前往“安装”页开始。</source>
            <translation> 环境满足安装条件，可前往“安装”页开始。</translation>
        </message>
        <message>
            <source> 请先处理阻塞项后再安装。</source>
            <translation> 请先处理阻塞项后再安装。</translation>
        </message>
        <message>
            <source>共 %1 项：通过 %2 · 提醒 %3 · 阻塞 %4 · 信息 %5</source>
            <translation>共 %1 项：通过 %2 · 提醒 %3 · 阻塞 %4 · 信息 %5</translation>
        </message>
        <message>
            <source>存在 %1 项阻塞，请先到“环境检查”页处理并重新检查。</source>
            <translation>存在 %1 项阻塞，请先到“环境检查”页处理并重新检查。</translation>
        </message>
        <message>
            <source>• 启用 Rime 方案：%1</source>
            <translation>• 启用 Rime 方案：%1</translation>
        </message>
        <message>
            <source>• 配置 %1 用户 profile 并启用小白 T9</source>
            <translation>• 配置 %1 用户 profile 并启用小白 T9</translation>
        </message>
        <message>
            <source>• 执行首次 Rime 部署</source>
            <translation>• 执行首次 Rime 部署</translation>
        </message>
        <message>
            <source>• 部署后重载输入法</source>
            <translation>• 部署后重载输入法</translation>
        </message>
        <message>
            <source>• 安装 Onboard T9 屏幕键盘布局</source>
            <translation>• 安装 Onboard T9 屏幕键盘布局</translation>
        </message>
        <message>
            <source>• 覆盖安装前先备份已有文件</source>
            <translation>• 覆盖安装前先备份已有文件</translation>
        </message>
        <message>
            <source>未选择任何安装步骤。</source>
            <translation>未选择任何安装步骤。</translation>
        </message>
        <message>
            <source>环境检查尚未完成。</source>
            <translation>环境检查尚未完成。</translation>
        </message>
        <message>
            <source>没有可恢复的安装事务。完成一次安装后可在此回滚。</source>
            <translation>没有可恢复的安装事务。完成一次安装后可在此回滚。</translation>
        </message>
        <message>
            <source>请选择一个安装事务。</source>
            <translation>请选择一个安装事务。</translation>
        </message>
        <message>
            <source>将恢复事务 %1：删除新增文件、还原被覆盖文件；回滚前先备份当前状态，完成后重新部署 Rime 并重载输入法。</source>
            <translation>将恢复事务 %1：删除新增文件、还原被覆盖文件；回滚前先备份当前状态，完成后重新部署 Rime 并重载输入法。</translation>
        </message>
        <message>
            <source>正在请求管理员授权并安装缺失依赖，请稍候…</source>
            <translation>正在请求管理员授权并安装缺失依赖，请稍候…</translation>
        </message>
        <message>
            <source>正在执行安装（写入用户目录、部署 Rime、重载输入法），请稍候…</source>
            <translation>正在执行安装（写入用户目录、部署 Rime、重载输入法），请稍候…</translation>
        </message>
        <message>
            <source>确认回滚事务 %1？

将删除该事务新增的文件，并恢复被覆盖的文件。</source>
            <translation>确认回滚事务 %1？

将删除该事务新增的文件，并恢复被覆盖的文件。</translation>
        </message>
        <message>
            <source>正在恢复安装事务（用户目录回滚、重新部署、重载输入法），请稍候…</source>
            <translation>正在恢复安装事务（用户目录回滚、重新部署、重载输入法），请稍候…</translation>
        </message>
    </context>
</TS>
