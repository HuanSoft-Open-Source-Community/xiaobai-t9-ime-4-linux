// SPDX-License-Identifier: MIT
// 小白 T9 应用身份：appid、桌面入口、图标与可执行文件命名。
//
// 命名与 Debian 打包布局 /opt/apps/cn.org.huansoft.xiaobai-t9-ime/files 对齐：
//   - 应用 AppID（包名）：cn.org.huansoft.xiaobai-t9-ime
//   - 安装器桌面入口 / 图标：cn.org.huansoft.xiaobai-t9-ime.installer
//   - 控制中心桌面入口 / 图标：cn.org.huansoft.xiaobai-t9-ime.settings
//   - 软键盘桌面入口 / 图标：cn.org.huansoft.xiaobai-t9-ime.keyboard
// 桌面入口文件为 <桌面 ID>.desktop；图标文件为 <图标名>.svg，主题查询使用同一名称。
#pragma once

#include <QString>

namespace t9 {
namespace app_identity {

/// 应用 AppID / Debian 包名。
QString appId();

/// 安装器桌面入口文件 ID（不含 .desktop 后缀），同时作为图标主题名称。
QString installerDesktopFileId();
/// 控制中心桌面入口文件 ID（不含 .desktop 后缀），同时作为图标主题名称。
QString settingsDesktopFileId();
/// 软键盘桌面入口（第三入口）文件 ID（不含 .desktop 后缀），同时作为图标主题名称。
/// 该入口通过项目包装器 t9-onboard 启动用户布局 xiaobai-t9：包装器在用户配置了
/// 背景图时叠加背景，否则直接回退到系统 onboard。
QString keyboardDesktopFileId();

/// 安装器图标主题名称（与 installerDesktopFileId() 相同）。
QString installerIconName();
/// 控制中心图标主题名称（与 settingsDesktopFileId() 相同）。
QString settingsIconName();
/// 软键盘图标主题名称（与 keyboardDesktopFileId() 相同）。
QString keyboardIconName();

/// 安装器可执行文件名：t9-installer。
QString installerExecutableName();
/// 控制中心可执行文件名：t9-settings。
QString settingsExecutableName();
/// 软键盘包装器可执行文件名：t9-onboard。
QString keyboardExecutableName();

/// 安装器界面显示名（随已安装的 QTranslator 切换 zh_CN / en_US）。
QString installerDisplayName();
/// 控制中心界面显示名（随已安装的 QTranslator 切换 zh_CN / en_US）。
QString settingsDisplayName();

} // namespace app_identity
} // namespace t9
