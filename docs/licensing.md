# 许可证与第三方组件

- 本项目代码（`linux/`、`debian/`、脚本与测试）及 `scheme/` 方案负载：**GPL-3.0-or-later**（GNU GPL v3 或更高版本），SPDX 标识 `GPL-3.0-or-later`。
- 根目录 `LICENSE` 为 GNU GPL v3 全文（2026-12-23 取自 <https://www.gnu.org/licenses/gpl-3.0.txt>）。
- 选择 GPLv3 是因为 `scheme/` 派生自 GPLv3 上游，GPLv3 与 LGPLv3 组合作品不能降级为 LGPL。

## 随包第三方组件

| 组件 | 位置 | 版本/来源 | 许可证 | 分发方式 |
| --- | --- | --- | --- | --- |
| 上游小白 T9 / `scheme/` | `scheme/` | <https://github.com/xiaobai9978/xiaobai-t9> `output/data/` 派生 | GPL-3.0-or-later | 源码/数据随仓库 |
| fcitx-rime | `linux/vendor/rime-lua/fcitx-rime.so` | 0.3.2，面向 UOS 20 / fcitx4 预构建 | GPL-2.0-or-later | 随包二进制，运行期仅部署到用户目录 |
| librime | `linux/vendor/rime-lua/librime.so.1.4.0` | 1.4.0，含 librime-lua 与 Lua 5.3.6 | BSD-3-Clause / MIT | 同上 |
| librime-lua | 编译入 `librime.so.1.4.0` | d284336，<https://github.com/hchunhui/librime-lua> | BSD-3-Clause | 同上 |
| Lua | 编译入 `librime.so.1.4.0` | 5.3.6 | MIT | 同上 |

其余组件（fcitx5/fcitx4、系统 librime、onboard、OpenCC 等）不随包分发，仅作为系统依赖调用。

分发源码或二进制包时请随附 `LICENSE`、`debian/copyright` 与 `linux/vendor/rime-lua/README.md` 中的源码获取说明；修改后的 GPLv3 代码按 GPLv3 提供对应源码。
