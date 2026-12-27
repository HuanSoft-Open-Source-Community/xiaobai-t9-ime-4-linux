// SPDX-License-Identifier: GPL-3.0-or-later
// 小白 T9 应用身份：appid、桌面入口、图标与可执行文件命名。
//
// 命名与 Debian 打包布局 /opt/apps/cn.org.huansoft.xiaobai-t9-ime/files 对齐：
//   - 应用 AppID（包名）：cn.org.huansoft.xiaobai-t9-ime
//   - 安装器桌面入口 / 图标：cn.org.huansoft.xiaobai-t9-ime.installer
//   - 控制中心桌面入口 / 图标：cn.org.huansoft.xiaobai-t9-ime.settings
//   - 软键盘桌面入口 / 图标：cn.org.huansoft.xiaobai-t9-ime.keyboard
// 桌面入口文件为 <桌面 ID>.desktop；图标文件为 <图标名>.svg，主题查询使用同一名称。
#pragma once

#include <QIcon>
#include <QString>
#include <QStringList>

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

/// 有序图标主题搜索路径：若 iconRoot 为存在的目录（canonical 后），把它加到 searchPaths
/// 最前（已存在则保持原顺序）；为空或不存在时原样返回。供构建目录与安装前缀共用，
/// 不写入任何全局状态，便于单元测试。
QStringList iconThemeSearchPathsForPrefix(const QStringList &searchPaths, const QString &iconRoot);

/// 把应用前缀 <applicationDirectory>/../share/icons 加入 QIcon::themeSearchPaths()。
/// applicationDirectory 为空或该目录不存在时返回 false 且不修改主题搜索路径。
bool ensurePrefixIconThemePath(const QString &applicationDirectory);

/// 在应用前缀中查找 <applicationDirectory>/../share/icons/hicolor/scalable/apps/<iconName>.svg，
/// 返回规范绝对路径；iconName 非法（空、含路径分隔符）或文件不存在时返回空字符串。
QString applicationIconFilePath(const QString &iconName, const QString &applicationDirectory);

/// 查找应用图标：先加入/查询前缀图标主题路径并按名称查询主题，主题无命中时回退到前缀内
/// 随包安装的 SVG 文件；两者都不可得时返回空 QIcon。
QIcon applicationIcon(const QString &iconName, const QString &applicationDirectory);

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
