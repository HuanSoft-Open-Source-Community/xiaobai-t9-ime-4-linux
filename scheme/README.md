# 小白 T9 Rime 方案负载（`scheme/`）

本目录是从上游小白 T9（<https://github.com/HuanSoft-Open-Source-Community/xiaobai-t9>）`output/data/` 派生并做 Linux 兼容调整的 Rime 方案负载，随项目以 GPL-3.0-or-later 分发。仓库不包含 Rime 引擎或二进制，实际输入由系统已有的 fcitx5-rime / fcitx-rime 与 librime 提供。

## 内容

| 路径 | 说明 |
| --- | --- |
| `manifest.json` | 安装清单（schema、主词典、导入词典、Lua、默认模板）与版本/SHA-256 |
| `xiaobai_simp.schema.yaml` | 小白 T9 主方案（九宫格/数字键映射、模糊音、Lua 开关） |
| `xiaobai_simp.dict.yaml` | 主词典（通过 `import_tables` 导入各词典与快捷短语词库） |
| `dicts/*.dict.yaml` | 导入词典（`ywz`、`word`、`luna_pinyin`、`sogou_*`、`punctuation` 等）；`xiaobai_quick_phrase.dict.yaml` 为控制中心“快捷短语”页面维护的 9 槽位词库（编码 7661–7669） |
| `lua/xiaobai_learning.lua` | 选词与改词记忆 |
| `lua/xiaobai_emoji.lua`、`lua/xiaobai_kaomoji.lua` | emoji / 颜文字联想 |
| `lua/t9_code_comment.lua` | 编码提示（数字/拼音展示，读取用户目录 `bmzs.txt`） |
| `lua/t9_code_comment.lua` 配套模板 `default.custom.yaml` | 默认配置模板；受管键由安装器/控制中心按需合并到用户目录 |

## 安装与写入位置

- 安装器把方案文件复制到用户 Rime 目录（fcitx5 为 `$XDG_DATA_HOME/fcitx5/rime`，fcitx4 为 `$XDG_CONFIG_HOME/fcitx/rime`），并把方案加入用户 `default.custom.yaml` 的 `schema_list`；从不修改 `/usr/share/rime-data`。
- 用户设置由控制中心写入用户目录的 `xiaobai_simp.custom.yaml`、`default.custom.yaml`、`bmzs.txt` 与 `dicts/xiaobai_quick_phrase.dict.yaml`（快捷短语，编码 7661–7669，保存后重新部署生效），写入规则与默认值见 [docs/control-center.md](../docs/control-center.md)。
- 方案同时绑定小键盘数字的 `KP_*`、`Shift+KP_*`（Onboard 在 NumLock 关闭时的输出）以及 NumLock 关闭/开启下的 `KP_End`/`KP_Down` 等导航变体，确保 `num_<num>` 始终输入编码、主键区数字仅用于选择候选或直接上屏数字。
- UOS 20 / librime 1.4.0 不支持 `send_sequence`，安装器会把方案中的主键区数字 `send_sequence` 绑定适配为 `{accept: N, send: KP_N, when: always}`（1–9；0 保持 `send: 0`），避免主键区数字进入 T9 编码；Deepin 25 / librime 1.17.0 保持原样。
- UOS 20 的 Onboard 在 NumLock 关闭时会附带 Shift 发送 `Shift+KP_*`，NumLock 开启时仍附带 Shift 发送 `Shift+KP_End` 等导航键；这些变体由方案 `key_binder` 统一映射为编码数字。
- 构建/安装方式见 [README.md](../README.md) 与 [docs/packaging.md](../docs/packaging.md)。

## 许可

GPL-3.0-or-later；第三方组件许可见 [docs/licensing.md](../docs/licensing.md)。
