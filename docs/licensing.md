# 许可证与第三方组件

- 本项目代码（`linux/`、`debian/`、脚本与测试）及 `scheme/` 方案负载：**GPL-3.0-or-later**（GNU GPL v3 或更高版本），SPDX 标识 `GPL-3.0-or-later`。
- 根目录 `LICENSE` 为 GNU GPL v3 全文（<https://www.gnu.org/licenses/gpl-3.0.txt>）。
- 选择 GPLv3 是因为 `scheme/` 派生自 GPLv3 上游，GPLv3 与 LGPLv3 组合作品不能降级为 LGPL。

## 第三方组件

| 组件 | 位置 | 版本/来源 | 许可证 | 分发方式 |
| --- | --- | --- | --- | --- |
| 上游小白 T9 / `scheme/` | `scheme/` | <https://github.com/HuanSoft-Open-Source-Community/xiaobai-t9> `output/data/` 派生 | GPL-3.0-or-later | 源码/数据随仓库 |
| fcitx-rime | `.tmp/rime-lua/fcitx-rime.so`（构建生成） | 0.3.2，<https://github.com/fcitx/fcitx-rime> | GPL-2.0-or-later | 不随源码仓库分发；构建/打包时生成，运行期仅部署到用户目录 |
| librime | `.tmp/rime-lua/librime.so.1.4.0`（构建生成） | 1.4.0，<https://github.com/rime/librime> | BSD-3-Clause | 同上 |
| librime-lua | 编译入 `librime.so.1.4.0` | d284336，<https://github.com/hchunhui/librime-lua> | BSD-3-Clause | 同上 |
| Lua | 编译入 `librime.so.1.4.0` | 5.3.6，<https://www.lua.org/> | MIT | 同上 |
| DTK Qt 样式插件（libchameleon.so） | `linux/vendor/dtk-theme/qt5/styles/libchameleon.so` | dde-qt5integration 5.6.17-1，<https://github.com/linuxdeepin/qt5integration> | GPL-3.0-or-later | 随源码仓库追踪；Qt5/DTK5 版本用于缺少系统 DTK 主题插件时随包分发，Qt6/DTK6 版本放 `qt6/`（ABI 不通用） |

其余组件（fcitx5/fcitx4、系统 librime、onboard、OpenCC 等）不随包分发，仅作为系统依赖调用。

`linux/vendor/rime-lua/build-rime-lua.sh` 提供上述运行库的构建流程与源码地址；生成二进制并分发时请随附 `LICENSE`、`debian/copyright` 与该脚本中的源码获取说明。修改后的 GPLv3 代码按 GPLv3 提供对应源码。
