// SPDX-License-Identifier: GPL-3.0-or-later
// fcitx4 classic-ui 皮肤格式（fcitx_skin.conf）与 fcitx5 SkinTheme 模型的双向映射。
#pragma once

#include "skin_theme.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace t9 {

struct Fcitx4SkinImages {
    QString panel;
    QString menuBackground;
    QString prev;
    QString next;
    QString active;
    QString inactive;
    QString inactive22;
    QString inactive24;
    QString inactive32;
    QString inactive48;
    QString inactive64;
    QString inactive96;
    QString inactive128;
    QString eng;
    QString bar;
    int panelLeft = 0;
    int panelRight = 0;
    int panelTop = 0;
    int panelBottom = 0;
    int menuLeft = 0;
    int menuRight = 0;
    int menuTop = 0;
    int menuBottom = 0;
    int prevWidth = 18;
    int prevHeight = 18;
    int nextWidth = 18;
    int nextHeight = 18;
};

/// 将 SkinTheme 与已解析的 fcitx4 图片文件名映射为 fcitx_skin.conf。
QByteArray fcitx4SkinConf(const SkinTheme &theme, const Fcitx4SkinImages &images);

/// 解析 fcitx_skin.conf 为 SkinTheme；themeDir 用于校验引用的 PNG 是否存在。
bool parseFcitx4SkinConf(const QByteArray &content, const QString &themeId, const QString &themeDir,
                         SkinTheme *out, QString *error, QStringList *warnings = nullptr);

/// fcitx4 颜色文本（r g b，0..255）与 SkinTheme 的 #rrggbbaa 互转。
QString fcitx4ColorToHex(const QString &raw);
QString fcitx4ColorFromHex(const QString &hex, const QString &fallback = QString());

} // namespace t9
