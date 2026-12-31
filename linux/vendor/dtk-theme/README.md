# DTK Chameleon Qt 样式插件（vendored）

`styles/libchameleon.so` 是 DTK 生态的 Chameleon Qt 样式插件（DTK Qt 主题的样式层），来自 Deepin 的 `dde-qtintegration` 项目（Debian 源码包名 `qt5integration`，二进制包 `dde-qt5integration` / `dde-qt6integration`，上游 <https://github.com/linuxdeepin/dde-qtintegration>，旧地址 <https://github.com/linuxdeepin/qt5integration>）。插件依赖 DTK 的 `libdtk*`，负责把 DTK 调色板与控件风格接入 Qt Widgets，因此按 DTK Qt 主题组件记录，而不是普通第三方主题。

## 主线与版本

- `master-uos-v20` 主线：`qt5/styles/libchameleon.so`，来自 UOS 20 `dde-qt5integration` 5.6.17-1；SHA-256 `16d946c4cb3bf73cc1116c0480da865fa289c29441ab4595e22e8147c3cbb55f`。
- `master` 主线：`qt6/styles/libchameleon.so`，来自 Deepin 27 `dde-qt6integration` 6.7.57（Debian 源码包 `qt5integration` 6.7.57）；SHA-256 `3ecdb821719ab21fa37bfbba6fe9c1b6ca9dc05ad50655381e9f54bdd63df1ed`。

Qt5 与 Qt6 插件的 Qt/DTK ABI 不同，必须按主线分别保存，不能共用同一份二进制。

## 来源与许可证冲突处理

- 上游 `qt5integration` 6.7.57 源码的 `styleplugins/chameleon/{main.cpp,common.h,chameleonstyle.h,chameleonstyle.cpp}` 文件头标注 `SPDX-License-Identifier: LGPL-3.0-or-later`，版权为 UnionTech Software Technology Co., Ltd.；`dstyleanimation.{h,cpp}` 来自 Qt，标注 `LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only`，版权为 The Qt Company Ltd.；上游仓库根 `LICENSE` 为 LGPLv3 全文（见同目录 `LICENSE.LGPL-3.0.txt`）。
- 但发行版 `qt5integration` 的 `debian/copyright` 将整个源码包统一标为 `GPL-3+`（`Files: *`），与源码文件头及根 `LICENSE` 的 LGPLv3 声明不一致。本仓库不改写上游版权与许可声明：以源码文件头为准按 LGPL-3.0-or-later（Qt 派生文件的 LGPL-3.0-only/GPL-2.0-only/GPL-3.0-only 三选一）记录，同时保留发行版元数据显示的 GPL-3+ 声明；两者均与本项目 GPL-3.0-or-later 兼容。
- 分发随包二进制时应保留本说明、`debian/copyright` 与 `LICENSE.LGPL-3.0.txt`，并按上游仓库和对应发行版源码包/版本提供源码获取方式。

`linux/scripts/bundle-app-deps.sh` 在构建机 Qt 插件目录缺少 `styles/libchameleon.so` 时，回退到 `qt<主版本>/styles/libchameleon.so`；可用 `T9_DTK_THEME_DIR` 覆盖主题目录。两侧都缺失时打包失败。
