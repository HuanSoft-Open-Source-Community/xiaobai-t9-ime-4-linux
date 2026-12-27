# 许可证、上游归属与第三方组件

本文件记录小白 T9 Linux 项目的许可证选择、兼容性分析、许可证全文下载来源与校验值，以及随包第三方组件的许可归属。日常使用与构建说明见 [`README.md`](../README.md) 与 [`docs/`](.) 下其它文档。

## 结论

- **本项目代码（`linux/`、`debian/` 打包文件、脚本、测试与构建文件）**：**GNU GPL v3 or later**，各源文件头统一使用 SPDX 标识 `GPL-3.0-or-later`。
- **`scheme/` 方案负载**：派生自上游小白 T9 的 `output/data/`，按上游 **GNU GPL v3** 归属，部署包与仓库内均按 `GPL-3+`（GPL-3.0-or-later）分发。
- **根目录 [`LICENSE`](../LICENSE)**：GNU GPL v3 全文（版本 3, 29 June 2007）。
- **为何不是 LGPL**：用户原始诉求为 LGPL，但若采用 LGPL-3.0，本项目作为包含/派生自 GPL-3.0-or-later 的 `scheme/` 与上游 GPLv3 负载的组合作品，无法仅以 LGPL-3.0 对外提供：LGPLv3 本身是叠加在 GPLv3 上的附加许可，GPLv3 代码与 LGPLv3 代码的组合作品整体仍须按 GPLv3 分发，不能反向“降级”为 LGPL。由于与 GPLv3 上游/方案负载存在该许可冲突，按用户约定回退到 **GPLv3**（`GPL-3.0-or-later`），与上游 `GPL-3+` 兼容。
- **与随包组件的兼容性**：
  - `fcitx-rime` 0.3.2（`GPL-2.0-or-later`）：GPLv2-or-later 可按 GPLv3 使用，与 GPLv3 组合作品兼容；
  - `librime` 1.4.0、`librime-lua` d284336（`BSD-3-Clause`）：与 GPLv3 兼容；
  - `Lua 5.3.6`（`MIT`）：与 GPLv3 兼容；
  - 以上兼容性使整个分发物可统一以 GPLv3 提供，同时保留各第三方文件自身的原始许可声明（见 `debian/copyright` 与 [`linux/vendor/rime-lua/README.md`](../linux/vendor/rime-lua/README.md)）。

## 许可证全文下载与校验

根目录 `LICENSE` 通过 `curl` 从 GNU 官方地址下载，未手工改动：

```bash
curl -fL --retry 3 --max-time 60 https://www.gnu.org/licenses/gpl-3.0.txt -o LICENSE
```

- 下载地址：<https://www.gnu.org/licenses/gpl-3.0.txt>（2026-12-23 获取）
- 文件大小：35,149 字节，674 行，ASCII 文本
- SHA-256：`3972dc9744f6499f0f9b2dbf76696f2ae7ad8af9b23dde66d6af86c9dfb36986`
- SHA-512：`d361e5e8201481c6346ee6a886592c51265112be550d5224f1a7a6e116255c2f1ab8788df579d9b8372ed7bfd19bac4b6e70e00b472642966ab5b319b99a2686`

核对方式：

```bash
sha256sum LICENSE  # 应输出上述 SHA-256
sha512sum LICENSE  # 应输出上述 SHA-512
```

上游 Windows 项目地址为 <https://github.com/xiaobai9978/xiaobai-t9>（GitHub 跳转至 HuanSoft-Open-Source-Community/xiaobai-t9），其仓库 `LICENSE.txt` 为 GPLv3 文本（大小 35,821 字节，与 GNU 官方文本存在换行/空白排版差异）；本项目根目录 `LICENSE` 以上述 GNU 官方下载文本为准。

## 第三方组件清单

| 组件 | 位置 | 版本/来源 | 许可证 | 分发方式 |
| --- | --- | --- | --- | --- |
| 上游小白 T9 / `scheme/` | `scheme/` | <https://github.com/xiaobai9978/xiaobai-t9> `output/data/` 派生并做 Linux 兼容修复 | GPL-3.0-or-later（上游 GPLv3） | 源码/数据随仓库；详见 `scheme/README.md`、`docs/rime-audit.md` |
| fcitx-rime | `linux/vendor/rime-lua/fcitx-rime.so` | 0.3.2，<https://github.com/fcitx/fcitx-rime>，面向 UOS 20/fcitx4 预构建 | GPL-2.0-or-later | 随包二进制；运行期仅部署到用户 XDG 目录 |
| librime | `linux/vendor/rime-lua/librime.so.1.4.0`（`librime.so.1` 软链） | 1.4.0，<https://github.com/rime/librime>，合入 librime-lua 与 Lua 5.3.6 静态编入 | BSD-3-Clause（含 Lua MIT） | 同上；可用 `linux/vendor/rime-lua/build-rime-lua.sh` 重建 |
| librime-lua | 编译入 `librime.so.1.4.0` | d284336635330c2cba499d4ece7445cfd4928370，<https://github.com/hchunhui/librime-lua> | BSD-3-Clause | 同上；适配补丁 `linux/vendor/rime-lua/librime-lua-1.4.0.patch` 也按 BSD-3-Clause 提供 |
| Lua | 静态编入 `librime.so.1.4.0` | 5.3.6，<https://www.lua.org/> | MIT | 同上 |
| 其余系统组件 | 不随包 | fcitx/fcitx5、librime 系统库、onboard、OpenCC、Rime/Weasel（Windows）、上游安装包等 | 各自许可 | 不在本仓库/二进制包内分发，仅作为系统依赖被调用 |

随包二进制清单与哈希见 `linux/vendor/rime-lua/manifest.json`（`fcitx-rime.so` SHA-256 `e65d7a085eea32991581e3e17ed903774a5879d66907acd3657959b9a71c278f`；`librime.so.1.4.0` SHA-256 `fb97d7df51a6b4bdb402b91a2f12de5936d5d74c096e772d4fa69340ae7c7f9c`）。重建脚本中的源码地址与上述上游仓库一致，随包分发时保留 `linux/vendor/rime-lua/README.md`、`debian/copyright` 与根 `LICENSE` 即可满足相应许可的署名与源码获取说明。

## 仓库内落盘与同步

- 全部 `.cpp`/`.h`/`.py`/`.sh`、CMake 与 `debian/rules` 文件头的 `SPDX-License-Identifier` 已统一为 `GPL-3.0-or-later`（主树与 `.tmp/uos-v20` 工作树各 109 个文件；`linux/settings/src/t9_check_box.h` 已随 DTK 原生重构删除）。
- `debian/copyright`：`Files: *`、`Files: debian/*` 改为 `License: GPL-3+`；保留 `scheme/*`（GPL-3+）、`fcitx-rime.so`（GPL-2+）、`librime.so.*`（BSD-3-Clause and MIT）；新增 `librime-lua-1.4.0.patch`（BSD-3-Clause）条目；`License: MIT` 独立段仅用于 Lua 5.3.6 与组合许可引用。
- `README.md` 的“第三方许可与上游归属 / Licensing”段落已按上述结论更新。
- 控制中心“关于”页许可证文案（`about_page.cpp:139`）改为“许可证：Linux 新增代码与方案负载均采用 GNU GPL v3（GPL-3.0-or-later）；随包第三方组件许可见项目文档。”，并同步 `linux/translations/t9-settings_{zh_CN,en_US}.ts`。
- 测试断言：`linux/tests/tst_package_layout.cpp` 校验 copyright 中的 GPL-3+、GPL-2+、补丁归属、`GPL-3.0-or-later` 说明与根 `LICENSE` 的 GPLv3 文本；`linux/settings/tests/tst_settings_ui.cpp` 校验关于页许可证文案含 `GPL-3.0-or-later` 与 `GNU GPL v3`。
- 上述变更已同步到 `.tmp/uos-v20`（`master-uos-v20`）工作树（本文件随主树复制）。

## 义务摘要

- 分发源码或二进制包时随附本 GPLv3 全文（`LICENSE`）、`debian/copyright` 与第三方许可声明；修改后的 GPLv3 代码按 GPLv3 提供对应源码。
- 随包 `fcitx-rime.so`、`librime.so.1.4.0` 的对应源码获取方式记录在 `linux/vendor/rime-lua/README.md` 与 `build-rime-lua.sh`，不得移除其许可与版权声明。
- 不随包分发系统组件（onboard、fcitx5 等），运行时仅通过用户 XDG 目录与系统接口交互。
