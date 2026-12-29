// SPDX-License-Identifier: GPL-3.0-or-later
// Onboard 布局资源结构测试：
// 1) xiaobai-t9.onboard 与 xiaobai-t9.svg 键位一一对应、XML 可解析、几何不重叠；
// 2) 九宫格为 7 8 9 / 4 5 6 / 1 2 3 / 0，左列标点与上游顺序一致；
// 3) 方向键为 ← ↓ → 同一行、↑ 居中在上，且 KP_Divide/KP_Subtract/KP_Multiply/KP_Add
//    的语义与标签、Rime key_binder（上页/上选/下页/下选）一致，防止布局或功能反转；
// 4) 顶部 settings/move/hide 按钮只使用 Onboard 内置 key_defs.xml 模板 id 与 svg_id，
//    不引入 Onboard 不支持的 action/command 属性；NumLock 为普通非粘滞 Num_Lock 按键；
// 5) 工具栏下第一行为 9 个候选选择键（主键盘数字 keysym 0x31..0x39，标签 1..9），
//    位于所有 T9 键行之上，与九宫格 KP_* 数字键共存；
// 6) 0 右侧为 KP_Decimal 前删编码键（num_.），退格键发送真实 BackSpace；
// 7) SVG 面板 380x413，所有按键不重叠、不越界。
#include "test_support.h"

#include <QFile>
#include <QList>
#include <QPair>
#include <QStringList>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>

using namespace t9test;

#ifndef T9_ONBOARD_RESOURCE_DIR
#error "T9_ONBOARD_RESOURCE_DIR must be defined by the build system"
#endif

namespace {

constexpr double kEpsilon = 0.01;

struct KeyDef {
    QString id;
    QString group;
    QString svgId;
    QString charValue;
    QString keysym;
    QString label;
    QString tooltip;
};

struct RectF {
    QString id;
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
};

bool nearlyEqual(double a, double b)
{
    return std::fabs(a - b) <= kEpsilon;
}

bool isInside(double a, double b)
{
    return a + kEpsilon < b;
}

bool overlaps(const RectF &a, const RectF &b)
{
    return isInside(a.x, b.x + b.w) && isInside(b.x, a.x + a.w)
        && isInside(a.y, b.y + b.h) && isInside(b.y, a.y + a.h);
}

const KeyDef *findKey(const QList<KeyDef> &keys, const QString &id)
{
    for (const KeyDef &key : keys) {
        if (key.id == id) {
            return &key;
        }
    }
    return nullptr;
}

const RectF *findRect(const QList<RectF> &rects, const QString &id)
{
    for (const RectF &rect : rects) {
        if (rect.id == id) {
            return &rect;
        }
    }
    return nullptr;
}

void checkRect(Context &ctx, const QList<RectF> &rects, const QString &id, RectF *out)
{
    const RectF *rect = findRect(rects, id);
    T9_CHECK(ctx, rect != nullptr);
    if (rect) {
        *out = *rect;
    }
}

} // namespace

int main()
{
    Context ctx;
    const QString resourceDir = QStringLiteral(T9_ONBOARD_RESOURCE_DIR);
    const QString layoutPath = resourceDir + QStringLiteral("/xiaobai-t9.onboard");
    const QString svgPath = resourceDir + QStringLiteral("/xiaobai-t9.svg");

    // ---------- 解析布局 ----------
    QFile layoutFile(layoutPath);
    T9_CHECK(ctx, layoutFile.open(QIODevice::ReadOnly | QIODevice::Text));
    QXmlStreamReader layoutXml(&layoutFile);
    QString layoutRoot;
    QString layoutId;
    QString layoutFormat;
    QString panelFile;
    QStringList includes;
    QList<KeyDef> keys;

    while (!layoutXml.atEnd()) {
        layoutXml.readNext();
        if (!layoutXml.isStartElement()) {
            continue;
        }
        const QString element = layoutXml.name().toString();
        const QXmlStreamAttributes attrs = layoutXml.attributes();
        if (element == QStringLiteral("keyboard")) {
            layoutRoot = element;
            layoutId = attrs.value(QStringLiteral("id")).toString();
            layoutFormat = attrs.value(QStringLiteral("format")).toString();
        } else if (element == QStringLiteral("include")) {
            includes.append(attrs.value(QStringLiteral("file")).toString());
        } else if (element == QStringLiteral("panel")) {
            panelFile = attrs.value(QStringLiteral("filename")).toString();
        } else if (element == QStringLiteral("key")) {
            // Onboard 3.2 按键仅支持这些属性；button/image 等由 key_defs.xml 模板继承。
            static const QStringList allowedAttributes = {
                QStringLiteral("id"),      QStringLiteral("group"), QStringLiteral("svg_id"),
                QStringLiteral("char"),    QStringLiteral("keysym"), QStringLiteral("label"),
                QStringLiteral("tooltip"),
            };
            for (const QXmlStreamAttribute &attr : attrs) {
                T9_CHECK(ctx, allowedAttributes.contains(attr.name().toString()));
            }
            KeyDef key;
            key.id = attrs.value(QStringLiteral("id")).toString();
            key.group = attrs.value(QStringLiteral("group")).toString();
            key.svgId = attrs.value(QStringLiteral("svg_id")).toString();
            key.charValue = attrs.value(QStringLiteral("char")).toString();
            key.keysym = attrs.value(QStringLiteral("keysym")).toString();
            key.label = attrs.value(QStringLiteral("label")).toString();
            key.tooltip = attrs.value(QStringLiteral("tooltip")).toString();
            keys.append(key);
        }
    }
    T9_CHECK(ctx, !layoutXml.hasError());
    if (layoutXml.hasError()) {
        std::fprintf(stderr, "layout XML error: %s\n", qPrintable(layoutXml.errorString()));
    }
    T9_CHECK_EQ(ctx, layoutRoot, QStringLiteral("keyboard"));
    T9_CHECK_EQ(ctx, layoutId, QStringLiteral("xiaobai-t9"));
    T9_CHECK_EQ(ctx, layoutFormat, QStringLiteral("3.2"));
    T9_CHECK_EQ(ctx, panelFile, QStringLiteral("xiaobai-t9.svg"));
    T9_CHECK_EQ(ctx, includes.count(QStringLiteral("key_defs.xml")), 1);

    // 34 个键：31 个输入/功能键（含 9 个候选键、NumLock、KP_Decimal）+ Onboard 内置 settings/move/hide 按钮。
    T9_CHECK_EQ(ctx, keys.size(), 34);
    QStringList keyIds;
    for (const KeyDef &key : keys) {
        keyIds.append(key.id);
    }
    T9_CHECK_EQ(ctx, keyIds.size(), 34);
    QStringList uniqueKeyIds = keyIds;
    std::sort(uniqueKeyIds.begin(), uniqueKeyIds.end());
    uniqueKeyIds.erase(std::unique(uniqueKeyIds.begin(), uniqueKeyIds.end()), uniqueKeyIds.end());
    T9_CHECK_EQ(ctx, uniqueKeyIds.size(), keyIds.size());

    const QStringList expectedIds = {
        QStringLiteral("settings"),     QStringLiteral("move"),     QStringLiteral("hide"),
        QStringLiteral("key-cand-1"),   QStringLiteral("key-cand-2"),   QStringLiteral("key-cand-3"),
        QStringLiteral("key-cand-4"),   QStringLiteral("key-cand-5"),   QStringLiteral("key-cand-6"),
        QStringLiteral("key-cand-7"),   QStringLiteral("key-cand-8"),   QStringLiteral("key-cand-9"),
        QStringLiteral("key-comma"),    QStringLiteral("key-7"),        QStringLiteral("key-8"),
        QStringLiteral("key-9"),        QStringLiteral("key-backspace"), QStringLiteral("key-period"),
        QStringLiteral("key-4"),        QStringLiteral("key-5"),        QStringLiteral("key-6"),
        QStringLiteral("key-numlock"),  QStringLiteral("key-subtract"),
        QStringLiteral("key-quest"),    QStringLiteral("key-1"),        QStringLiteral("key-2"),
        QStringLiteral("key-3"),        QStringLiteral("key-divide"),   QStringLiteral("key-add"),
        QStringLiteral("key-multiply"), QStringLiteral("key-excl"),     QStringLiteral("key-0"),
        QStringLiteral("key-decimal"),  QStringLiteral("key-enter"),
    };
    QStringList sortedKeyIds = keyIds;
    std::sort(sortedKeyIds.begin(), sortedKeyIds.end());
    QStringList sortedExpected = expectedIds;
    std::sort(sortedExpected.begin(), sortedExpected.end());
    T9_CHECK_EQ(ctx, sortedKeyIds, sortedExpected);
    // 布局文件中的键顺序：settings/move/hide、候选行 1..9，随后是原 T9 键区。
    T9_CHECK_EQ(ctx, keyIds, expectedIds);

    // 按钮：复用 key_defs.xml 的 settings/move/hide 模板，仅通过 svg_id 关联几何。
    for (const QString &buttonId : {QStringLiteral("settings"), QStringLiteral("move"), QStringLiteral("hide")}) {
        const KeyDef *button = findKey(keys, buttonId);
        T9_CHECK(ctx, button != nullptr);
        if (!button) {
            continue;
        }
        T9_CHECK_EQ(ctx, button->svgId, QStringLiteral("key-") + buttonId);
        T9_CHECK(ctx, button->charValue.isEmpty());
        T9_CHECK(ctx, button->keysym.isEmpty());
        T9_CHECK(ctx, button->label.isEmpty());
        T9_CHECK(ctx, !button->tooltip.isEmpty());
    }

    // 候选行：9 个主键盘区数字键（keysym 0x31..0x39，非 KP_*），标签 1..9，用于选择候选。
    for (int i = 1; i <= 9; ++i) {
        const KeyDef *key = findKey(keys, QStringLiteral("key-cand-%1").arg(i));
        T9_CHECK(ctx, key != nullptr);
        if (!key) {
            continue;
        }
        T9_CHECK_EQ(ctx, key->group, QStringLiteral("t9-candidate"));
        T9_CHECK_EQ(ctx, key->keysym, QStringLiteral("0x3") + QString::number(i));
        T9_CHECK_EQ(ctx, key->label, QString::number(i));
        T9_CHECK(ctx, key->charValue.isEmpty());
        T9_CHECK(ctx, key->svgId.isEmpty());
        T9_CHECK(ctx, key->tooltip.contains(QStringLiteral("候选")));
    }

    // 数字键：九宫格 7 8 9 / 4 5 6 / 1 2 3 与 0，带字母与中文标点提示。
    const QList<QPair<QString, QString>> digitLabels = {
        {QStringLiteral("key-1"), QStringLiteral("1\nPQRS")},
        {QStringLiteral("key-2"), QStringLiteral("2\nTUV")},
        {QStringLiteral("key-3"), QStringLiteral("3\nWXYZ")},
        {QStringLiteral("key-4"), QStringLiteral("4\nGHI")},
        {QStringLiteral("key-5"), QStringLiteral("5\nJKL")},
        {QStringLiteral("key-6"), QStringLiteral("6\nMNO")},
        {QStringLiteral("key-7"), QStringLiteral("7\n，。？！")},
        {QStringLiteral("key-8"), QStringLiteral("8\nABC")},
        {QStringLiteral("key-9"), QStringLiteral("9\nDEF")},
    };
    for (const auto &entry : digitLabels) {
        const KeyDef *key = findKey(keys, entry.first);
        T9_CHECK(ctx, key != nullptr);
        if (!key) {
            continue;
        }
        T9_CHECK_EQ(ctx, key->label, entry.second);
        const int digit = entry.first.mid(4).toInt();
        T9_CHECK_EQ(ctx, key->keysym, QStringLiteral("0xffb") + QString::number(digit));
    }
    const KeyDef *key0 = findKey(keys, QStringLiteral("key-0"));
    T9_CHECK(ctx, key0 != nullptr);
    if (key0) {
        T9_CHECK_EQ(ctx, key0->label, QStringLiteral("0\n空格"));
        T9_CHECK_EQ(ctx, key0->keysym, QStringLiteral("0xffb0"));
    }

    // 标点键与功能键语义。
    const QList<QPair<QString, QString>> punctChars = {
        {QStringLiteral("key-comma"), QStringLiteral("，")},
        {QStringLiteral("key-period"), QStringLiteral("。")},
        {QStringLiteral("key-quest"), QStringLiteral("？")},
        {QStringLiteral("key-excl"), QStringLiteral("！")},
    };
    for (const auto &entry : punctChars) {
        const KeyDef *key = findKey(keys, entry.first);
        T9_CHECK(ctx, key != nullptr);
        if (!key) {
            continue;
        }
        T9_CHECK_EQ(ctx, key->charValue, entry.second);
        T9_CHECK_EQ(ctx, key->label, entry.second);
        T9_CHECK(ctx, key->keysym.isEmpty());
    }
    const KeyDef *backspace = findKey(keys, QStringLiteral("key-backspace"));
    T9_CHECK(ctx, backspace != nullptr);
    if (backspace) {
        T9_CHECK_EQ(ctx, backspace->keysym, QStringLiteral("0xff08"));
        T9_CHECK_EQ(ctx, backspace->label, QStringLiteral("⌫\n退格"));
        T9_CHECK(ctx, backspace->tooltip.contains(QStringLiteral("BackSpace")));
    }
    // KP_Decimal 前删编码键：位于 0 右侧，供 Rime key_binder 删除当前编码位。
    const KeyDef *decimal = findKey(keys, QStringLiteral("key-decimal"));
    T9_CHECK(ctx, decimal != nullptr);
    if (decimal) {
        T9_CHECK_EQ(ctx, decimal->keysym, QStringLiteral("0xffae"));
        T9_CHECK_EQ(ctx, decimal->label, QStringLiteral(".\n前删"));
        T9_CHECK(ctx, decimal->charValue.isEmpty());
        T9_CHECK(ctx, decimal->tooltip.contains(QStringLiteral("KP_Decimal")));
    }
    // NumLock：普通 Num_Lock 按键，点击发送 keysym 切换系统状态，不设置 modifier/sticky 属性。
    const KeyDef *numlock = findKey(keys, QStringLiteral("key-numlock"));
    T9_CHECK(ctx, numlock != nullptr);
    if (numlock) {
        T9_CHECK_EQ(ctx, numlock->keysym, QStringLiteral("0xff7f"));
        T9_CHECK_EQ(ctx, numlock->label, QStringLiteral("Nm\nLk"));
        T9_CHECK(ctx, numlock->charValue.isEmpty());
        T9_CHECK(ctx, numlock->tooltip.contains(QStringLiteral("NumLock")));
        T9_CHECK(ctx, numlock->tooltip.contains(QStringLiteral("不粘滞")));
    }
    const KeyDef *enter = findKey(keys, QStringLiteral("key-enter"));
    T9_CHECK(ctx, enter != nullptr);
    if (enter) {
        T9_CHECK_EQ(ctx, enter->keysym, QStringLiteral("0xff8d"));
        T9_CHECK_EQ(ctx, enter->label, QStringLiteral("↵\n确认"));
    }

    // 方向键标签、tooltip 与 Rime key_binder 语义一致（防功能反转）。
    struct NavExpectation {
        QString id;
        QString keysym;
        QString label;
        QString tooltipPart;
    };
    const QList<NavExpectation> navs = {
        {QStringLiteral("key-divide"), QStringLiteral("0xffaf"), QStringLiteral("←"),
         QStringLiteral("上页")},
        {QStringLiteral("key-subtract"), QStringLiteral("0xffad"), QStringLiteral("↑"),
         QStringLiteral("上选")},
        {QStringLiteral("key-multiply"), QStringLiteral("0xffaa"), QStringLiteral("→"),
         QStringLiteral("下页")},
        {QStringLiteral("key-add"), QStringLiteral("0xffab"), QStringLiteral("↓"),
         QStringLiteral("下选")},
    };
    for (const NavExpectation &nav : navs) {
        const KeyDef *key = findKey(keys, nav.id);
        T9_CHECK(ctx, key != nullptr);
        if (!key) {
            continue;
        }
        T9_CHECK_EQ(ctx, key->keysym, nav.keysym);
        T9_CHECK_EQ(ctx, key->label, nav.label);
        T9_CHECK(ctx, key->tooltip.contains(nav.tooltipPart));
        T9_CHECK(ctx, key->charValue.isEmpty());
    }

    // ---------- 解析 SVG 几何 ----------
    QFile svgFile(svgPath);
    T9_CHECK(ctx, svgFile.open(QIODevice::ReadOnly | QIODevice::Text));
    QXmlStreamReader svgXml(&svgFile);
    QString svgRoot;
    QString svgWidth;
    QString svgHeight;
    QString svgViewBox;
    QList<RectF> rects;

    while (!svgXml.atEnd()) {
        svgXml.readNext();
        if (!svgXml.isStartElement()) {
            continue;
        }
        const QString element = svgXml.name().toString();
        const QXmlStreamAttributes attrs = svgXml.attributes();
        if (element == QStringLiteral("svg")) {
            svgRoot = element;
            svgWidth = attrs.value(QStringLiteral("width")).toString();
            svgHeight = attrs.value(QStringLiteral("height")).toString();
            svgViewBox = attrs.value(QStringLiteral("viewBox")).toString();
        } else if (element == QStringLiteral("rect")) {
            RectF rect;
            rect.id = attrs.value(QStringLiteral("id")).toString();
            rect.x = attrs.value(QStringLiteral("x")).toDouble();
            rect.y = attrs.value(QStringLiteral("y")).toDouble();
            rect.w = attrs.value(QStringLiteral("width")).toDouble();
            rect.h = attrs.value(QStringLiteral("height")).toDouble();
            rects.append(rect);
        }
    }
    T9_CHECK(ctx, !svgXml.hasError());
    if (svgXml.hasError()) {
        std::fprintf(stderr, "svg XML error: %s\n", qPrintable(svgXml.errorString()));
    }
    T9_CHECK_EQ(ctx, svgRoot, QStringLiteral("svg"));
    T9_CHECK_EQ(ctx, svgWidth, QStringLiteral("380"));
    T9_CHECK_EQ(ctx, svgHeight, QStringLiteral("413"));
    T9_CHECK_EQ(ctx, svgViewBox, QStringLiteral("0 0 380 413"));

    // SVG 矩形与布局键一一对应（使用 svg_id 或 id），无重复、无越界、无重叠。
    T9_CHECK_EQ(ctx, rects.size(), keys.size());
    QStringList rectIds;
    for (const RectF &rect : rects) {
        T9_CHECK(ctx, !rect.id.isEmpty());
        T9_CHECK(ctx, rect.w > 0.0 && rect.h > 0.0);
        T9_CHECK(ctx, rect.x >= 0.0 && rect.y >= 0.0);
        T9_CHECK(ctx, rect.x + rect.w <= 380.0 + kEpsilon);
        T9_CHECK(ctx, rect.y + rect.h <= 413.0 + kEpsilon);
        rectIds.append(rect.id);
    }
    QStringList sortedRectIds = rectIds;
    std::sort(sortedRectIds.begin(), sortedRectIds.end());
    sortedRectIds.erase(std::unique(sortedRectIds.begin(), sortedRectIds.end()), sortedRectIds.end());
    T9_CHECK_EQ(ctx, sortedRectIds.size(), rectIds.size());

    QStringList expectedRectIds;
    for (const KeyDef &key : keys) {
        const QString rectId = key.svgId.isEmpty() ? key.id : key.svgId;
        expectedRectIds.append(rectId);
        T9_CHECK(ctx, findRect(rects, rectId) != nullptr);
    }
    std::sort(expectedRectIds.begin(), expectedRectIds.end());
    T9_CHECK_EQ(ctx, sortedRectIds, expectedRectIds);

    for (int i = 0; i < rects.size(); ++i) {
        for (int j = i + 1; j < rects.size(); ++j) {
            if (overlaps(rects.at(i), rects.at(j))) {
                std::fprintf(stderr, "overlap: %s / %s\n", qPrintable(rects.at(i).id),
                             qPrintable(rects.at(j).id));
            }
            T9_CHECK(ctx, !overlaps(rects.at(i), rects.at(j)));
        }
    }

    // ---------- 几何布局断言 ----------
    RectF rSet, rMove, rHide, rComma, r7, r8, r9, rBack, rPeriod, r4, r5, r6, rMul, rSub, rNum, rDiv, rQuest;
    RectF r1, r2, r3, rAdd, rExcl, r0, rDec, rEnter;
    QList<RectF> rCands;
    checkRect(ctx, rects, QStringLiteral("key-settings"), &rSet);
    checkRect(ctx, rects, QStringLiteral("key-move"), &rMove);
    checkRect(ctx, rects, QStringLiteral("key-hide"), &rHide);
    checkRect(ctx, rects, QStringLiteral("key-comma"), &rComma);
    checkRect(ctx, rects, QStringLiteral("key-7"), &r7);
    checkRect(ctx, rects, QStringLiteral("key-8"), &r8);
    checkRect(ctx, rects, QStringLiteral("key-9"), &r9);
    checkRect(ctx, rects, QStringLiteral("key-backspace"), &rBack);
    checkRect(ctx, rects, QStringLiteral("key-period"), &rPeriod);
    checkRect(ctx, rects, QStringLiteral("key-4"), &r4);
    checkRect(ctx, rects, QStringLiteral("key-5"), &r5);
    checkRect(ctx, rects, QStringLiteral("key-6"), &r6);
    checkRect(ctx, rects, QStringLiteral("key-numlock"), &rNum);
    checkRect(ctx, rects, QStringLiteral("key-subtract"), &rSub);
    checkRect(ctx, rects, QStringLiteral("key-divide"), &rDiv);
    checkRect(ctx, rects, QStringLiteral("key-multiply"), &rMul);
    checkRect(ctx, rects, QStringLiteral("key-quest"), &rQuest);
    checkRect(ctx, rects, QStringLiteral("key-1"), &r1);
    checkRect(ctx, rects, QStringLiteral("key-2"), &r2);
    checkRect(ctx, rects, QStringLiteral("key-3"), &r3);
    checkRect(ctx, rects, QStringLiteral("key-add"), &rAdd);
    checkRect(ctx, rects, QStringLiteral("key-excl"), &rExcl);
    checkRect(ctx, rects, QStringLiteral("key-0"), &r0);
    checkRect(ctx, rects, QStringLiteral("key-decimal"), &rDec);
    checkRect(ctx, rects, QStringLiteral("key-enter"), &rEnter);
    for (int i = 1; i <= 9; ++i) {
        RectF rCand;
        checkRect(ctx, rects, QStringLiteral("key-cand-%1").arg(i), &rCand);
        rCands.append(rCand);
    }

    // 顶部工具栏位于主键区上方。
    T9_CHECK(ctx, nearlyEqual(rSet.y, 8.0));
    T9_CHECK(ctx, nearlyEqual(rSet.h, 36.0));
    T9_CHECK(ctx, nearlyEqual(rMove.y, 8.0));
    T9_CHECK(ctx, nearlyEqual(rMove.h, 36.0));
    T9_CHECK(ctx, nearlyEqual(rHide.y, 8.0));
    T9_CHECK(ctx, nearlyEqual(rHide.h, 36.0));
    // 设置、移动、隐藏三个等宽按钮依次排列，总宽不超过 8..372 安全区。
    T9_CHECK(ctx, nearlyEqual(rSet.w, rMove.w));
    T9_CHECK(ctx, nearlyEqual(rMove.w, rHide.w));
    T9_CHECK(ctx, rSet.x + rSet.w < rMove.x);
    T9_CHECK(ctx, rMove.x + rMove.w < rHide.x);
    T9_CHECK(ctx, rHide.x + rHide.w <= 372.0 + kEpsilon);
    T9_CHECK(ctx, rSet.y + rSet.h < r7.y);

    // 候选行：工具栏正下方（y=49，高 48），9 个 36 宽等宽键、间距 5，铺满 8..372；
    // 位于所有原 T9 键（20 个键）之上，且 toolbar 之下。
    T9_CHECK(ctx, rSet.y + rSet.h < rCands.at(0).y);
    T9_CHECK(ctx, nearlyEqual(rCands.at(0).y, 49.0));
    T9_CHECK(ctx, nearlyEqual(rCands.at(0).h, 48.0));
    T9_CHECK(ctx, nearlyEqual(rCands.at(0).x, 8.0));
    T9_CHECK(ctx, nearlyEqual(rCands.at(8).x + rCands.at(8).w, 372.0));
    for (int i = 0; i < rCands.size(); ++i) {
        T9_CHECK(ctx, nearlyEqual(rCands.at(i).w, 36.0));
        T9_CHECK(ctx, nearlyEqual(rCands.at(i).h, rCands.at(0).h));
        T9_CHECK(ctx, nearlyEqual(rCands.at(i).y, rCands.at(0).y));
        if (i > 0) {
            T9_CHECK(ctx, nearlyEqual(rCands.at(i).x - (rCands.at(i - 1).x + rCands.at(i - 1).w), 5.0));
        }
    }
    T9_CHECK(ctx, rCands.at(0).y + rCands.at(0).h < rComma.y);
    for (const QString &id : expectedIds) {
        if (id == QStringLiteral("settings") || id == QStringLiteral("move")
            || id == QStringLiteral("hide")
            || id.startsWith(QStringLiteral("key-cand-"))) {
            continue;
        }
        const RectF *rect = findRect(rects, id);
        T9_CHECK(ctx, rect != nullptr);
        if (rect) {
            T9_CHECK(ctx, rCands.at(0).y + rCands.at(0).h < rect->y);
        }
    }

    // 第一行为 7 8 9，第二行 4 5 6，第三行 1 2 3，第四行 0。
    T9_CHECK(ctx, nearlyEqual(r7.y, r8.y) && nearlyEqual(r8.y, r9.y));
    T9_CHECK(ctx, r7.x < r8.x && r8.x < r9.x);
    T9_CHECK(ctx, nearlyEqual(r4.x, r7.x) && nearlyEqual(r5.x, r8.x) && nearlyEqual(r6.x, r9.x));
    T9_CHECK(ctx, r7.y < r4.y && r4.y < r1.y && r1.y < r0.y);
    T9_CHECK(ctx, nearlyEqual(r1.x, r7.x) && nearlyEqual(r2.x, r8.x) && nearlyEqual(r3.x, r9.x));
    // 0 横跨两列，位于 1 2 3 下方同一行；0 右侧为 KP_Decimal 前删编码键。
    T9_CHECK(ctx, r0.y > r1.y);
    T9_CHECK(ctx, nearlyEqual(r0.x, r1.x));
    T9_CHECK(ctx, nearlyEqual(r0.x + r0.w, r2.x + r2.w));
    T9_CHECK(ctx, r0.x + r0.w < rDec.x);
    T9_CHECK(ctx, nearlyEqual(rDec.x, r3.x));
    T9_CHECK(ctx, nearlyEqual(rDec.w, r3.w));
    T9_CHECK(ctx, nearlyEqual(rDec.y, r0.y));
    T9_CHECK(ctx, rDec.x + rDec.w < rEnter.x);
    T9_CHECK(ctx, rDec.x + rDec.w <= r9.x + r9.w + kEpsilon);

    // 左列标点自上而下为 ， 。 ？ ！，且位于数字区左侧。
    T9_CHECK(ctx, nearlyEqual(rComma.x, rPeriod.x) && nearlyEqual(rPeriod.x, rQuest.x)
                      && nearlyEqual(rQuest.x, rExcl.x));
    T9_CHECK(ctx, rComma.y < rPeriod.y && rPeriod.y < rQuest.y && rQuest.y < rExcl.y);
    T9_CHECK(ctx, rComma.x + rComma.w < r7.x);

    // 方向键：上排仅 ↑（居中），下排 ← ↓ → 同行；按 Rime 语义排列。
    T9_CHECK(ctx, rSub.y < rDiv.y);
    T9_CHECK(ctx, nearlyEqual(rDiv.y, rAdd.y) && nearlyEqual(rAdd.y, rMul.y));
    T9_CHECK(ctx, rDiv.x < rAdd.x && rAdd.x < rMul.x);
    T9_CHECK(ctx, nearlyEqual(rAdd.x, rSub.x));
    T9_CHECK(ctx, nearlyEqual(rAdd.w, rSub.w));
    T9_CHECK(ctx, nearlyEqual(rSub.y, rNum.y));
    T9_CHECK(ctx, rNum.x + rNum.w < rSub.x);
    T9_CHECK(ctx, rDiv.x >= rBack.x - kEpsilon);
    T9_CHECK(ctx, rMul.x + rMul.w <= rBack.x + rBack.w + kEpsilon);
    // 方向键位于数字区右侧，不侵占 9/6/3 列。
    T9_CHECK(ctx, rNum.x > r6.x + r6.w);
    T9_CHECK(ctx, rDiv.x > r3.x + r3.w);
    // 退格在右上、确认在右下，与数字区同排。
    T9_CHECK(ctx, nearlyEqual(rBack.y, r7.y));
    T9_CHECK(ctx, nearlyEqual(rBack.x, rNum.x));
    T9_CHECK(ctx, nearlyEqual(rEnter.y, r0.y));
    T9_CHECK(ctx, nearlyEqual(rEnter.x, rBack.x));

    // 朝向显式断言：向上/向下箭头各在其语义位置（拒绝上下反转）。
    T9_CHECK(ctx, rSub.y < rAdd.y);
    T9_CHECK(ctx, rDiv.x < rMul.x);

    return finish(ctx, "tst_onboard_layout");
}
