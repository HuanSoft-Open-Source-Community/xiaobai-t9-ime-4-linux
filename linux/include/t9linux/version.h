// SPDX-License-Identifier: GPL-3.0-or-later
// 小白 T9 Linux 公共核心库 - 版本与构建信息
#pragma once

#include <QString>

// 由 CMake 通过 PUBLIC 编译定义注入；未通过 CMake 构建时保持安全默认值。
#ifndef T9_QT_MAJOR
#define T9_QT_MAJOR 0
#endif
#ifndef T9_DTK_MAJOR
#define T9_DTK_MAJOR 0
#endif
#ifndef T9_DTK_VERSION
#define T9_DTK_VERSION "unknown"
#endif

#define T9_LINUX_VERSION "0.1.0.0~alpha1"

namespace t9 {

/// 库版本字符串（语义化版本）。
const char *libraryVersion();

/// 构建时使用的 Qt / DTK 工具链摘要，例如 "Qt 6 / DTK 6 (6.7.52)"。
QString buildSummary();

} // namespace t9
