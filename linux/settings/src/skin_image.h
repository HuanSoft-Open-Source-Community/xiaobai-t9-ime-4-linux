// SPDX-License-Identifier: GPL-3.0-or-later
// 皮肤图片组：生成配方几何、9-slice PNG 生成与 PNG 校验（docs/skin-audit.md §7.4）。
#pragma once

#include "skin_theme.h"

#include <QByteArray>
#include <QImage>
#include <QSize>

namespace t9 {

/// 单个 PNG 资源上限（2 MiB）。
constexpr qint64 kSkinMaxPngBytes = 2 * 1024 * 1024;
/// 单个 PNG 尺寸上限（4096×4096）。
constexpr int kSkinMaxPngDimension = 4096;

/// 生成图的 9-slice 几何：margin=M、canvas=S、投影外扩 sL/sR/sT/sB。
struct SkinRoleGeometry {
    int margin = 0;
    int canvas = 0;
    int shadowL = 0;
    int shadowR = 0;
    int shadowT = 0;
    int shadowB = 0;
    bool hasShadow = false;
};

/// 计算角色生成图几何（与 §7.4 公式一致；符号角色固定画布、无 9-slice）。
SkinRoleGeometry skinRoleGeometry(SkinImageRole role, const SkinRoleRecipe &recipe);

/// 按配方生成一张透明底 ARGB 图片（内存图，不写盘）。失败返回空图并设置 error。
QImage skinGenerateRoleImage(SkinImageRole role, const SkinRoleRecipe &recipe, QString *error = nullptr);

/// 将图片编码为 PNG 字节流。失败返回空并设置 error。
QByteArray skinEncodePng(const QImage &image, QString *error = nullptr);

/// 校验 PNG 字节流：签名、IHDR 尺寸（≤4096×4096）、≤2 MiB、可完整解码。
bool skinValidatePngBytes(const QByteArray &data, QSize *size = nullptr, QString *error = nullptr);

} // namespace t9
