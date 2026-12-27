// SPDX-License-Identifier: GPL-3.0-or-later
// 窗口平台与标题栏策略（纯函数，不依赖 DTK Widget / QApplication）。
//
// 背景：DTK5（UOS 20，Qt 5.11）下 DTitlebar 默认处于嵌入模式——系统窗口管理器
// 已经绘制标题栏时，DTitlebar 只保留分隔线；只有运行在 DXCB 平台插件
// （isDXcbPlatform()==true）时才由 DTitlebar 替换系统标题栏。若在普通 xcb 平台
// 上强行 setEmbedMode(false)，就会在 GTK/窗口管理器标题栏之外再画出第二个标题栏。
//
// 本模块给出与 Qt/DTK 无关的判定：
//   - 是否允许在构造 DApplication 前启用 DXCB（不覆盖显式选择的离屏/最小/wayland 平台）；
//   - 当前平台是否应把标题栏交给 DTK 绘制（仅 DXCB，或没有系统标题栏的离屏/最小平台）。
#pragma once

#include <QProcessEnvironment>
#include <QString>

namespace t9 {
namespace window_platform {

/// 是否允许尝试启用 DXCB 插件：只有未指定 QT_QPA_PLATFORM（默认 xcb）或显式指定 xcb
/// （如 "xcb"、"xcb;..."，不含 dxcb 片段）时为 true；offscreen/minimal/wayland 等
/// 显式平台环境保持原样，返回 false。environment 参数便于单元测试。
bool dxcbPluginAllowed(const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment());

/// 仅依据平台名判断是否允许启用 DXCB，语义同 dxcbPluginAllowed 的字符串版本。
bool dxcbPluginAllowedForPlatform(const QString &platformName);

/// 窗口是否应由 DTK 自绘标题栏（即令 DTitlebar 退出嵌入模式）：
///   - DXCB 已启用（isDxcbPlatform()==true）：true，DTK 标题栏替换系统标题栏；
///   - 离屏/最小平台（无系统窗口管理器）：true，保留离屏截图与自检中的可见标题栏；
///   - 其它平台（普通 xcb、wayland 等）：false，保持 DTK 默认嵌入模式，避免双标题栏。
bool platformUsesNativeTitlebar(bool isDxcbPlatform, const QString &platformName);

} // namespace window_platform
} // namespace t9
