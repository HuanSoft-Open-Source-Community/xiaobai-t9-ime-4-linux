# 构建、安装与打包

## 工具链

- 支持 Deepin 25、OpenKylin 2.0 SP2、KylinOS V10 SP1、Kylin OS V11 与 UOS 20；工具链覆盖 Qt 6.8 / DTK 6.7 与 Qt 5.11 / DTK 5.6。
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
<prefix>/lib/libt9linux.so -> libt9linux.so.0 -> libt9linux.so.0.1.0.0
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

### 依赖库打包（KylinOS V10 SP1 / Kylin OS V11 / OpenKylin 2.0 SP2）

`linux/scripts/build-deb.sh` 统一封装 deb 构建，提供两种依赖策略：

```bash
# 不打包依赖库（默认；由系统提供 Qt/DTK 等运行库，保留 shlibs Depends）
linux/scripts/build-deb.sh --no-bundle-deps --qt 6 --dtk 6

# 打包依赖库（KOS V10 等依赖不全或版本不一致环境）
linux/scripts/build-deb.sh --bundle-deps --qt 5 --dtk 5
```

- `--bundle-deps` 通过 `linux/scripts/bundle-app-deps.sh` 用 `ldd` 解析 `files/bin` 下 ELF 可执行文件与随包 Qt 插件的传递依赖，复制到 `/opt/apps/<appid>/files/lib/<soname>`；排除 glibc 核心库、动态加载器、GCC C++ 运行库、fcitx 库与 GPU/GL 驱动栈（KOS 自带这些基线库，避免与系统 DRI/驱动冲突），主要打包 Qt/DTK 生态库及其所需 ICU 等版本敏感依赖。
- `t9-settings`、`t9-installer` 安装 RPATH 为 `$ORIGIN/../lib`，存在随包库时优先加载；打包步骤同时生成 `files/lib/t9linux/bundled-libs.manifest` 记录来源。
- 同时从构建机 Qt 插件目录复制平台插件（`platforms/libqxcb.so`、`libqoffscreen.so`、`libdxcb.so`）、DTK Chameleon Qt 样式插件（`styles/libchameleon.so`，DTK 生态 `dde-qtintegration` 项目提供的 Qt 主题样式层，为麒麟等不含 DTK Qt 主题的系统提供标准 DTK 界面样式）、SVG/JPEG/WebP 等 imageformats、iconengines、platformthemes 与 xcbglintegrations 到 `files/plugins/` 并生成 `files/bin/qt.conf`；启动时优先使用随包插件，避免目标系统 Qt 插件版本不匹配导致窗体打不开或回退为 Fusion 样式（已在 KOS V10 SP1 使用 UOS Qt5/DTK5 构建验证）。
- 构建机为不含 DTK Qt 主题的非 UOS/Deepin 发行版时，`styles/libchameleon.so` 回退使用仓库内 `linux/vendor/dtk-theme/qt<主版本>/styles/libchameleon.so`（也可用 `T9_DTK_THEME_DIR` 覆盖）；两侧都缺失时打包失败。插件按 Qt/DTK ABI 区分版本：Qt5/DTK5 放 `qt5/`（`master-uos-v20`），Qt6/DTK6 放 `qt6/`（`master`），同一份二进制不能跨主版本复用；来源与许可冲突处理见 [licensing.md](licensing.md)。
- 启用 `--bundle-deps` 时，`debian/rules` 调用 `linux/scripts/filter-bundled-shlibdeps.sh` 从 `shlibs:Depends` 移除已随包复制的库所属包，保留 `libc6` 等基线依赖，避免目标系统因缺少对应包或版本不一致而拒绝安装。
- `--dry-run` 可只打印 Qt/DTK 选择、依赖策略与预期 `.deb` 路径；产物默认输出到仓库根 `dist/`。
- fcitx4 / UOS 基线默认随包 Rime Lua 运行库：`build-deb.sh` 自动使用仓库根 `.tmp/rime-lua`（需先运行 `bash linux/vendor/rime-lua/build-rime-lua.sh` 生成），或通过 `--rime-runtime-dir <目录>` 指定；缺失时实际打包会明确失败，避免打出缺少 Lua 插件支持的包（显式 `--no-rime-runtime` 可跳过）。
- UOS 20 / KylinOS V10 SP1 使用 Qt5/DTK5（`--qt 5 --dtk 5`）；Deepin 25 / Kylin OS V11 / OpenKylin 2.0 SP2 使用 Qt6/DTK6（`--qt 6 --dtk 6` 或默认 `AUTO`）。
- 已在 KOS V10 SP1（Ubuntu 20.04 基线，glibc 2.28）上用 UOS Qt5/DTK5 构建的 `--bundle-deps` 包验证：控制中心与部署安装器窗体均可正常打开，随包 Qt 插件/库（含 `styles/libchameleon.so` DTK 样式插件）优先加载，界面保持 DTK 原生设计，不依赖系统 DTK 与不兼容 Qt 插件。

## 资源与安全

- 方案负载在 `scheme/manifest.json` 中列出；安装器不修改系统共享 Rime 数据，且升级/覆盖安装时保留用户已有的快捷短语词库 `dicts/xiaobai_quick_phrase.dict.yaml`（仅缺失时从模板创建）。
- `linux/vendor/rime-lua/` 只保存构建脚本与源码补丁，二进制生成到 `.tmp/rime-lua`；安装后的运行库仅在 fcitx4 环境部署到用户目录。许可说明见 [licensing.md](licensing.md)。
- 图标同时提供 SVG 与 16/24/32/48/64/128/256 PNG，避免旧 DTK 的 SVG 图标缓存写入用户缓存目录。
