// SPDX-License-Identifier: GPL-3.0-or-later
// fcitx 输入法框架抽象。核心库不假定 fcitx5，fcitx4 与 fcitx5 均为一等公民。
#pragma once

#include <QString>

namespace t9 {

enum class FcitxFramework {
    Unknown = 0,
    Fcitx4 = 4,
    Fcitx5 = 5,
};

/// 稳定的机器可读标识："fcitx4" / "fcitx5" / "unknown"。
QString fcitxFrameworkId(FcitxFramework framework);

/// 解析标识，接受 "fcitx4"、"fcitx5"、"4"、"5"（大小写不敏感）；其余返回 Unknown。
FcitxFramework fcitxFrameworkFromId(const QString &id);

/// 面向界面的名称："Fcitx 4" / "Fcitx 5" / "未知"。
QString fcitxFrameworkDisplayName(FcitxFramework framework);

} // namespace t9
