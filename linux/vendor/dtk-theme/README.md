# DTK Qt 样式插件（vendored）

- `qt5/styles/libchameleon.so`：Qt5/DTK5 样式插件，来自 UOS 20 的 `dde-qt5integration` 5.6.17-1（上游 <https://github.com/linuxdeepin/qt5integration>），许可证 GPL-3.0-or-later，SHA-256 `16d946c4cb3bf73cc1116c0480da865fa289c29441ab4595e22e8147c3cbb55f`。
- `qt6/`：预留给 `master`（Qt6/DTK6）主线，需放入 Deepin 25 / 对应 `dde-qt6integration` 的 `styles/libchameleon.so`。Qt5 与 Qt6 插件的 Qt/DTK ABI 不同，不能共用同一份二进制。
- `linux/scripts/bundle-app-deps.sh` 在构建机 Qt 插件目录缺少 `styles/libchameleon.so` 时，回退到 `qt<主版本>/styles/libchameleon.so`；可用 `T9_DTK_THEME_DIR` 覆盖主题目录。两侧都缺失时打包失败。
