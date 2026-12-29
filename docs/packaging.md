# 构建、安装与打包

## 工具链

- 支持 Deepin 25（Qt 6.8 / DTK 6.7）与 UOS 20（Qt 5.11 / DTK 5.6）。
- Qt 与 DTK 主版本必须一致，可通过 `-DT9_QT_MAJOR` 与 `-DT9_DTK_MAJOR` 显式指定；`AUTO` 优先 Qt6/DTK6，找不到时回退 Qt5/DTK5。
- CMake 最低版本 3.16，C++17；Qt5 最低要求 5.11。
- 翻译目录：`linux/translations/{t9-installer,t9-settings}_{zh_CN,en_US}.ts`，使用 `lrelease` 生成 4 个 `.qm`；`t9-update-translations` 目标可重新提取源文案。

## Rime Lua 运行库

面向 UOS 20 / fcitx4 的 Rime Lua 运行库不纳入源码仓库，按需用脚本下载源码并构建到仓库根目录的 `.tmp/rime-lua`：

```bash
bash linux/vendor/rime-lua/build-rime-lua.sh
```

CMake 配置默认查找 `.tmp/rime-lua`，并在目录存在 `manifest.json` 时把它安装到 `<prefix>/lib/t9linux/rime-lua`；未生成时构建与测试仍可进行，只是安装树不包含该运行库。也可通过 `-DT9_RIME_RUNTIME_DIR=<目录>` 指定其他已构建的运行库目录。

## 构建命令

```bash
# 本地快速构建（自动选择工具链）
linux/scripts/build.sh --build-dir .tmp/build

# Deepin 25
cmake -S linux -B .tmp/build-deepin -G Ninja \
  -DT9_QT_MAJOR=6 -DT9_DTK_MAJOR=6 \
  -DT9_BUILD_SETTINGS=ON -DT9_BUILD_INSTALLER=ON -DT9_BUILD_TESTS=ON -DT9_BUILD_TRANSLATIONS=ON
cmake --build .tmp/build-deepin -j4
ctest --test-dir .tmp/build-deepin --output-on-failure

# UOS 20
cmake -S linux -B .tmp/build-uos -G Ninja \
  -DT9_QT_MAJOR=5 -DT9_DTK_MAJOR=5 \
  -DT9_LRELEASE_EXECUTABLE=/usr/lib/qt5/bin/lrelease \
  -DT9_LUPDATE_EXECUTABLE=/usr/lib/qt5/bin/lupdate
cmake --build .tmp/build-uos -j4
ctest --test-dir .tmp/build-uos --output-on-failure
```

## 安装树

`cmake --install <build> --prefix <prefix>` 安装：

```text
<prefix>/bin/{t9-installer,t9-settings,t9-onboard}
<prefix>/include/t9linux/*.h
<prefix>/lib/libt9linux.a
<prefix>/lib/cmake/t9linux/*.cmake
<prefix>/lib/t9linux/rime-lua/{fcitx-rime.so,librime.so.1,librime.so.1.4.0,manifest.json}  # 已生成 .tmp/rime-lua 时
<prefix>/share/t9linux/scheme/...           # Rime 方案负载
<prefix>/share/t9linux/onboard/...          # Onboard 布局与 SVG
<prefix>/share/t9linux/i18n/*.qm            # 4 个翻译文件
<prefix>/share/icons/hicolor/{scalable,16x16..256x256}/apps/<appid>.{installer,settings,keyboard}.{svg,png}
<prefix>/share/applications/<appid>.{installer,settings,keyboard}.desktop
```

- 运行时按 `<appDir>/../share/t9linux/...` 查找翻译、方案与 Onboard 资源；图标优先从 `<appDir>/../share/icons/hicolor/` 加载 PNG。
- 桌面入口 `Exec`：
  - installer：`t9-installer`
  - settings：`t9-settings`
  - keyboard：`t9-onboard --layout xiaobai-t9 --size 380x413`

## Debian 与 `/opt/apps` 布局

- 包名：`cn.org.huansoft.xiaobai-t9-ime`；`debian/rules` 调用 CMake 并将安装树暂存到 `debian/.../opt/apps/cn.org.huansoft.xiaobai-t9-ime/files/`。
- `linux/scripts/stage-apps-layout.sh` 生成 `entries/applications/*.desktop` 与 `entries/icons/...`，把 `Exec` 改写为 `/opt/apps/<appid>/files/bin/...`。
- `debian/links` 将桌面入口与图标链接到 `/usr/share/applications` 与 `/usr/share/icons/hicolor/scalable/apps`，供启动台发现；`StartupWMClass` 与 `app_identity` 一致。
- 需要随包分发 fcitx4 运行库时，先执行 `bash linux/vendor/rime-lua/build-rime-lua.sh` 生成 `.tmp/rime-lua`，再更新 `debian/changelog` 并运行 `dpkg-buildpackage -us -uc -b`。

## 资源与安全

- 方案负载在 `scheme/manifest.json` 中列出；安装器不修改系统共享 Rime 数据。
- `linux/vendor/rime-lua/` 只保存构建脚本与源码补丁，二进制生成到 `.tmp/rime-lua`；安装后的运行库仅在 fcitx4 环境部署到用户目录。许可说明见 [licensing.md](licensing.md)。
- 图标同时提供 SVG 与 16/24/32/48/64/128/256 PNG，避免旧 DTK 的 SVG 图标缓存写入用户缓存目录。
