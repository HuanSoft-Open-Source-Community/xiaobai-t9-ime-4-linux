// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/framework.h"

namespace t9 {

QString fcitxFrameworkId(FcitxFramework framework)
{
    switch (framework) {
    case FcitxFramework::Fcitx4:
        return QStringLiteral("fcitx4");
    case FcitxFramework::Fcitx5:
        return QStringLiteral("fcitx5");
    case FcitxFramework::Unknown:
        break;
    }
    return QStringLiteral("unknown");
}

FcitxFramework fcitxFrameworkFromId(const QString &id)
{
    const QString normalized = id.trimmed().toLower();
    if (normalized == QLatin1String("fcitx4") || normalized == QLatin1String("4")) {
        return FcitxFramework::Fcitx4;
    }
    if (normalized == QLatin1String("fcitx5") || normalized == QLatin1String("5")) {
        return FcitxFramework::Fcitx5;
    }
    return FcitxFramework::Unknown;
}

QString fcitxFrameworkDisplayName(FcitxFramework framework)
{
    switch (framework) {
    case FcitxFramework::Fcitx4:
        return QStringLiteral("Fcitx 4");
    case FcitxFramework::Fcitx5:
        return QStringLiteral("Fcitx 5");
    case FcitxFramework::Unknown:
        break;
    }
    return QStringLiteral("未知");
}

} // namespace t9
