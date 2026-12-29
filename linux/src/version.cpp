// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/version.h"

#include <QString>

namespace t9 {

const char *libraryVersion()
{
    return T9_LINUX_VERSION;
}

QString buildSummary()
{
#if T9_QT_MAJOR > 0 && T9_DTK_MAJOR > 0
    return QStringLiteral("Qt %1 / DTK %2 (%3)")
        .arg(T9_QT_MAJOR)
        .arg(T9_DTK_MAJOR)
        .arg(QString::fromUtf8(T9_DTK_VERSION));
#else
    return QStringLiteral("未通过 CMake 构建（工具链未知）");
#endif
}

} // namespace t9
