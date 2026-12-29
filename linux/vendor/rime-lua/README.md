# 随包 Rime Lua 运行库（fcitx4 / librime 1.4.0）

UOS 20 等系统的 fcitx4 使用不带 Lua 插件的 librime 1.4.0，而 T9 方案依赖 `rime.lua` 中的
`lua_translator` / `lua_filter`。本目录提供面向 fcitx4 的随包运行库，安装树落在
`<prefix>/lib/t9linux/rime-lua`，由 `t9-onboard`（以及安装器/控制中心的“部署 Rime Lua
运行库”修复动作）在运行期按需部署到当前用户的 `$XDG_CONFIG_HOME/fcitx/lib`，
不修改系统 `/usr/share/fcitx`、`/usr/lib` 或 `/usr/share/rime-data`。

## 内容

| 文件 | 说明 |
| --- | --- |
| `fcitx-rime.so` | fcitx-rime 0.3.2，链接随包 librime，`RUNPATH=$ORIGIN` |
| `librime.so.1.4.0` | librime 1.4.0 合入 librime-lua d284336 与 Lua 5.3.6（Lua 插件静态编入） |
| `librime.so.1` | 指向 `librime.so.1.4.0` 的软链（安装/部署时写入普通文件） |
| `manifest.json` | 版本、文件大小与 SHA-256 清单；部署前逐项校验 |
| `librime-lua-1.4.0.patch` | librime-lua 适配 librime 1.4.0 的补丁（`active_engine` → `active_context`、`*module` 语法、`rime_api` 全局与 `Component.Translator`） |
| `build-rime-lua.sh` | 在 UOS 20 / Debian 系 fcitx4 环境重建本目录二进制的脚本 |

## 许可

- librime：BSD-3-Clause（<https://github.com/rime/librime> 1.4.0）
- librime-lua：BSD-3-Clause（<https://github.com/hchunhui/librime-lua> d284336）
- `librime-lua-1.4.0.patch`：派生自 librime-lua d284336，BSD-3-Clause（见根目录 `debian/copyright` 与 `docs/licensing.md`）
- Lua 5.3.6：MIT（<https://www.lua.org/>）
- fcitx-rime：GPL-2.0-or-later（<https://github.com/fcitx/fcitx-rime> 0.3.2）

二进制随包分发时请同时保留上述项目的许可与对应源码获取方式（见 `build-rime-lua.sh` 中的 URL）。

## 部署规则（与 `t9linux::RimeRuntime`、`t9-onboard` 一致）

- 仅 fcitx4 使用；fcitx5 跳过。
- 目标目录：`$XDG_CONFIG_HOME/fcitx/lib`（默认 `~/.config/fcitx/lib`，fcitx4 用户库优先于系统库）；
  部署标记：`$XDG_DATA_HOME/t9linux/rime-lua/installed.json`。
- 原子替换；目标文件/目录为符号链接或非普通文件时拒绝写入；已有文件内容不同且不是本程序
  部署（未被标记跟踪）时拒绝覆盖；全部已是最新时不写任何文件。
- 失败时输出明确告警并继续启动，不阻断软键盘与输入法。
