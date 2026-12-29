// SPDX-License-Identifier: GPL-3.0-or-later
// 皮肤图片生成与校验实现。详见 skin_image.h。
#include "skin_image.h"

#include <QBuffer>
#include <QPainter>
#include <QPolygonF>
#include <QVector>

#include <cmath>
#include <cstring>

namespace t9 {

namespace {

int clampInt(int value, int lo, int hi)
{
    return qBound(lo, value, hi);
}

void boxBlurPass(QVector<float> &data, int w, int h, int radius, bool horizontal)
{
    if (radius <= 0) {
        return;
    }
    const int window = 2 * radius + 1;
    QVector<float> out(data.size());
    if (horizontal) {
        for (int y = 0; y < h; ++y) {
            const float *row = data.constData() + y * w;
            float sum = 0.0f;
            for (int x = -radius; x <= radius; ++x) {
                sum += row[clampInt(x, 0, w - 1)];
            }
            for (int x = 0; x < w; ++x) {
                out[y * w + x] = sum / window;
                sum -= row[clampInt(x - radius, 0, w - 1)];
                sum += row[clampInt(x + radius + 1, 0, w - 1)];
            }
        }
    } else {
        for (int x = 0; x < w; ++x) {
            float sum = 0.0f;
            for (int y = -radius; y <= radius; ++y) {
                sum += data[clampInt(y, 0, h - 1) * w + x];
            }
            for (int y = 0; y < h; ++y) {
                out[y * w + x] = sum / window;
                sum -= data[clampInt(y - radius, 0, h - 1) * w + x];
                sum += data[clampInt(y + radius + 1, 0, h - 1) * w + x];
            }
        }
    }
    data = out;
}

/// 由形状掩膜（ARGB32，alpha 表示覆盖度）做近似高斯投影：两遍可分离盒式模糊。
QImage buildShadowImage(const QImage &mask, int blur, const QColor &shadowColor, int canvas)
{
    const int w = canvas;
    const int h = canvas;
    QVector<float> alpha(w * h, 0.0f);
    for (int y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(mask.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            alpha[y * w + x] = float(qAlpha(line[x]));
        }
    }
    const int r = clampInt(blur, 0, 16);
    boxBlurPass(alpha, w, h, r, true);
    boxBlurPass(alpha, w, h, r, false);
    boxBlurPass(alpha, w, h, r, true);
    boxBlurPass(alpha, w, h, r, false);

    QImage shadow(w, h, QImage::Format_ARGB32_Premultiplied);
    shadow.fill(Qt::transparent);
    const int sr = shadowColor.red();
    const int sg = shadowColor.green();
    const int sb = shadowColor.blue();
    const int sa = shadowColor.alpha();
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(shadow.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const float a = alpha[y * w + x] * float(sa) / 255.0f;
            if (a <= 0.5f) {
                continue;
            }
            const int ia = clampInt(int(std::lround(a)), 0, 255);
            line[x] = qRgba(sr * ia / 255, sg * ia / 255, sb * ia / 255, ia);
        }
    }
    return shadow;
}

QImage symbolImage(SkinImageRole role, const QColor &color)
{
    int size = 0;
    QPolygonF points;
    switch (role) {
    case SkinImageRole::PrevPage:
        size = 18;
        points << QPointF(11, 4) << QPointF(6, 9) << QPointF(11, 14);
        break;
    case SkinImageRole::NextPage:
        size = 18;
        points << QPointF(7, 4) << QPointF(12, 9) << QPointF(7, 14);
        break;
    case SkinImageRole::CheckBox:
        size = 16;
        points << QPointF(3.5, 8.5) << QPointF(6.5, 11.5) << QPointF(12.5, 4.5);
        break;
    case SkinImageRole::SubMenu:
        size = 12;
        points << QPointF(4, 2.5) << QPointF(8.5, 6) << QPointF(4, 9.5);
        break;
    default:
        return QImage();
    }
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color, 2.0);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawPolyline(points);
    painter.end();
    return image;
}

QImage roundedPanelImage(SkinImageRole role, const SkinRoleRecipe &recipe, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return QImage();
    };
    bool ok = false;
    const QString fillNorm = SkinTheme::normalizeColor(recipe.fill, &ok);
    if (!ok) {
        return fail(QStringLiteral("图片填充色非法：%1").arg(recipe.fill));
    }
    const QColor fill = SkinTheme::toColor(fillNorm);
    QString borderNorm = SkinTheme::normalizeColor(recipe.border, &ok);
    if (!ok) {
        return fail(QStringLiteral("图片描边色非法：%1").arg(recipe.border));
    }
    const QColor border = SkinTheme::toColor(borderNorm);
    QString shadowNorm = QStringLiteral("#00000000");
    QColor shadowColor;
    if (recipe.shadow) {
        shadowNorm = SkinTheme::normalizeColor(recipe.shadowColor, &ok);
        if (!ok) {
            return fail(QStringLiteral("图片投影色非法：%1").arg(recipe.shadowColor));
        }
        shadowColor = SkinTheme::toColor(shadowNorm);
    }

    const SkinRoleGeometry geometry = skinRoleGeometry(role, recipe);
    const int canvas = geometry.canvas;
    const int radius = clampInt(recipe.radius, 0, 32);
    const int borderWidth = clampInt(recipe.borderWidth, 0, 8);

    const bool isPanel = role == SkinImageRole::Panel || role == SkinImageRole::MenuBackground;
    QRectF shapeRect;
    if (isPanel) {
        shapeRect = QRectF(geometry.shadowL, geometry.shadowT, canvas - geometry.shadowL - geometry.shadowR,
                           canvas - geometry.shadowT - geometry.shadowB);
    } else {
        shapeRect = QRectF(0, 0, canvas, canvas);
    }

    QImage image(canvas, canvas, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    if (isPanel && geometry.hasShadow && shadowColor.alpha() > 0) {
        const int blur = clampInt(recipe.shadowBlur, 0, 16);
        const int dx = clampInt(recipe.shadowDx, -16, 16);
        const int dy = clampInt(recipe.shadowDy, -16, 16);
        // 掩膜中直接画上偏移后的形状；模糊会按像素半径向外扩散到 canvas 内。
        QImage mask(canvas, canvas, QImage::Format_ARGB32);
        mask.fill(Qt::transparent);
        {
            QPainter mp(&mask);
            mp.setRenderHint(QPainter::Antialiasing, true);
            mp.setPen(Qt::NoPen);
            mp.setBrush(Qt::white);
            mp.drawRoundedRect(shapeRect.translated(dx, dy), radius, radius);
            mp.end();
        }
        const QImage shadow = buildShadowImage(mask, blur, shadowColor, canvas);
        QPainter painter(&image);
        painter.drawImage(0, 0, shadow);
        painter.end();
    }

    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(shapeRect, radius, radius);
        if (borderWidth > 0 && border.alpha() > 0) {
            const qreal inset = borderWidth / 2.0;
            const QRectF strokeRect = shapeRect.adjusted(inset, inset, -inset, -inset);
            const qreal strokeRadius = qMax<qreal>(0.0, radius - inset);
            QPen pen(border, borderWidth);
            pen.setJoinStyle(Qt::MiterJoin);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            if (strokeRect.width() > 0 && strokeRect.height() > 0) {
                painter.drawRoundedRect(strokeRect, strokeRadius, strokeRadius);
            }
        }
        painter.end();
    }
    return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

} // namespace

SkinRoleGeometry skinRoleGeometry(SkinImageRole role, const SkinRoleRecipe &recipe)
{
    SkinRoleGeometry g;
    const int radius = clampInt(recipe.radius, 0, 32);
    const int borderWidth = clampInt(recipe.borderWidth, 0, 8);
    switch (role) {
    case SkinImageRole::Panel:
    case SkinImageRole::MenuBackground: {
        if (recipe.shadow) {
            g.hasShadow = true;
            const int blur = clampInt(recipe.shadowBlur, 0, 16);
            const int dx = clampInt(recipe.shadowDx, -16, 16);
            const int dy = clampInt(recipe.shadowDy, -16, 16);
            g.shadowL = blur + qMax(0, -dx);
            g.shadowR = blur + qMax(0, dx);
            g.shadowT = blur + qMax(0, -dy);
            g.shadowB = blur + qMax(0, dy);
        }
        const int p = qMax(qMax(g.shadowL, g.shadowR), qMax(g.shadowT, g.shadowB));
        g.margin = radius + borderWidth + p;
        g.canvas = 2 * g.margin + 16;
        break;
    }
    case SkinImageRole::Highlight:
    case SkinImageRole::MenuHighlight:
        g.margin = radius + borderWidth + 2;
        g.canvas = 2 * g.margin + 16;
        break;
    case SkinImageRole::PrevPage:
    case SkinImageRole::NextPage:
        g.canvas = 18;
        break;
    case SkinImageRole::CheckBox:
        g.canvas = 16;
        break;
    case SkinImageRole::SubMenu:
        g.canvas = 12;
        break;
    }
    return g;
}

QImage skinGenerateRoleImage(SkinImageRole role, const SkinRoleRecipe &recipe, QString *error)
{
    if (error) {
        error->clear();
    }
    switch (role) {
    case SkinImageRole::Panel:
    case SkinImageRole::MenuBackground:
    case SkinImageRole::Highlight:
    case SkinImageRole::MenuHighlight:
        return roundedPanelImage(role, recipe, error);
    case SkinImageRole::PrevPage:
    case SkinImageRole::NextPage:
    case SkinImageRole::CheckBox:
    case SkinImageRole::SubMenu: {
        bool ok = false;
        const QString fillNorm = SkinTheme::normalizeColor(recipe.fill, &ok);
        if (!ok) {
            if (error) {
                *error = QStringLiteral("符号颜色非法：%1").arg(recipe.fill);
            }
            return QImage();
        }
        return symbolImage(role, SkinTheme::toColor(fillNorm));
    }
    }
    if (error) {
        *error = QStringLiteral("未知的图片角色");
    }
    return QImage();
}

QByteArray skinEncodePng(const QImage &image, QString *error)
{
    if (error) {
        error->clear();
    }
    if (image.isNull()) {
        if (error) {
            *error = QStringLiteral("图片为空，无法编码为 PNG");
        }
        return QByteArray();
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QStringLiteral("无法打开内存缓冲");
        }
        return QByteArray();
    }
    if (!image.save(&buffer, "PNG")) {
        if (error) {
            *error = QStringLiteral("PNG 编码失败");
        }
        return QByteArray();
    }
    buffer.close();
    return bytes;
}

bool skinValidatePngBytes(const QByteArray &data, QSize *size, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (error) {
        error->clear();
    }
    if (data.isEmpty()) {
        return fail(QStringLiteral("PNG 数据为空"));
    }
    if (data.size() > kSkinMaxPngBytes) {
        return fail(QStringLiteral("PNG 文件大小 %1 字节超过 %2 MiB 上限")
                        .arg(data.size())
                        .arg(kSkinMaxPngBytes / (1024 * 1024)));
    }
    if (data.size() < 33) {
        return fail(QStringLiteral("PNG 数据过短"));
    }
    static const unsigned char signature[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    const unsigned char *bytes = reinterpret_cast<const unsigned char *>(data.constData());
    if (std::memcmp(bytes, signature, 8) != 0) {
        return fail(QStringLiteral("不是有效的 PNG 文件（文件签名不匹配）"));
    }
    // 第一个块必须是 IHDR：长度 13（偏移 8..11）、类型（12..15）、宽高（16..23）。
    if (std::memcmp(bytes + 12, "IHDR", 4) != 0) {
        return fail(QStringLiteral("PNG 缺少 IHDR 头"));
    }
    const quint32 width = (quint32(bytes[16]) << 24) | (quint32(bytes[17]) << 16) | (quint32(bytes[18]) << 8)
                          | quint32(bytes[19]);
    const quint32 height = (quint32(bytes[20]) << 24) | (quint32(bytes[21]) << 16) | (quint32(bytes[22]) << 8)
                           | quint32(bytes[23]);
    if (width == 0 || height == 0 || width > quint32(kSkinMaxPngDimension)
        || height > quint32(kSkinMaxPngDimension)) {
        return fail(QStringLiteral("PNG 尺寸 %1×%2 超过 %3×%3 上限")
                        .arg(width)
                        .arg(height)
                        .arg(kSkinMaxPngDimension));
    }
    const QImage image = QImage::fromData(data, "PNG");
    if (image.isNull()) {
        return fail(QStringLiteral("PNG 解码失败"));
    }
    if (image.width() != int(width) || image.height() != int(height)) {
        return fail(QStringLiteral("PNG 头部尺寸与解码结果不一致"));
    }
    if (size) {
        *size = image.size();
    }
    return true;
}

} // namespace t9
