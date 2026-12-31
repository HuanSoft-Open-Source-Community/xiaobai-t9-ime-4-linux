// SPDX-License-Identifier: GPL-3.0-or-later
// 皮肤设置页实现：DTK 原生控件；全部读写委托 SkinStore，页面自身只做展示、离线预览与
// 用户交互（危险操作二次确认、外部修改冲突确认、导入导出路径选择）。
// 布局与预览均在内存中完成，不写系统目录、不保存任何硬编码用户路径。
#include "skin_page.h"

#include <QAbstractItemView>
#include <QAbstractButton>
#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDialog>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFontMetricsF>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QItemSelectionModel>
#include <QLinearGradient>
#include <QModelIndex>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QStyle>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QWidget>

#include <DArrowLineDrawer>
#include <DDialog>
#include <DColorDialog>
#include <DComboBox>
#include <DFileDialog>
#include <DFontSizeManager>
#include <DFrame>
#include <DLabel>
#include <DLineEdit>
#include <DListView>
#include <DPalette>
#include <DPushButton>
#include <DStandardItem>
#include <DStyledItemDelegate>
#include <DSuggestButton>
#include <DSwitchButton>
#include <DWarningButton>

#include "skin_image.h"
#include "skin_theme.h"

using namespace Dtk::Widget;

namespace t9 {
namespace {

constexpr int kListRowHeight = 40;
constexpr int kListMinVisibleRows = 3;
constexpr int kListMaxVisibleRows = 6;
constexpr int kPreviewWidth = 560;
constexpr int kPreviewHeight = 340;
constexpr int kPreviewLabelWidth = 360;
constexpr int kPreviewLabelHeight = 218;
constexpr int kOnboardPreviewWidth = 160;
constexpr int kOnboardPreviewHeight = 100;
constexpr int kRoleNone = -1;

struct LoadedImage {
    QByteArray pngBytes;
    QString fileName;
    bool converted = false;
};

const QStringList &supportedImageSuffixes()
{
    static const QStringList suffixes = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("gif"),
        QStringLiteral("tif"), QStringLiteral("tiff"),
    };
    return suffixes;
}

/// 选择图片统一入口：PNG 直接校验读取；常见格式通过系统 ffmpeg 转为 PNG 后再按同一规则校验。
bool loadImageForSkin(const QString &sourcePath, LoadedImage *result, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (!result) {
        return fail(QStringLiteral("输出参数为空"));
    }
    const QFileInfo info(sourcePath);
    if (info.isSymLink()) {
        return fail(QStringLiteral("拒绝符号链接图片文件"));
    }
    if (!info.exists() || !info.isFile()) {
        return fail(QStringLiteral("图片文件不存在或不是常规文件"));
    }
    const QString suffix = info.suffix().toLower();
    if (!supportedImageSuffixes().contains(suffix)) {
        return fail(QStringLiteral("不支持的图片格式“%1”；支持 PNG、JPG/JPEG、WebP、BMP、GIF、TIFF")
                        .arg(suffix.isEmpty() ? info.fileName() : suffix));
    }
    if (suffix == QLatin1String("png")) {
        QString validateError;
        if (!SkinStore::validatePngFile(sourcePath, &validateError)) {
            return fail(validateError);
        }
        QFile file(sourcePath);
        if (!file.open(QIODevice::ReadOnly)) {
            return fail(QStringLiteral("无法读取图片文件：%1").arg(file.errorString()));
        }
        const QByteArray bytes = file.readAll();
        file.close();
        if (bytes.isEmpty()) {
            return fail(QStringLiteral("图片文件为空"));
        }
        result->pngBytes = bytes;
        result->fileName = info.fileName();
        result->converted = false;
        return true;
    }

    QString ffmpeg = qEnvironmentVariable("T9_FFMPEG").trimmed();
    if (ffmpeg.isEmpty()) {
        ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    }
    if (ffmpeg.isEmpty()) {
        return fail(QStringLiteral("未找到系统 ffmpeg，无法转换非 PNG 图片"));
    }
    QTemporaryDir tempDir(QDir::tempPath() + QStringLiteral("/t9-image-convert-XXXXXX"));
    if (!tempDir.isValid()) {
        return fail(QStringLiteral("无法创建图片转换临时目录：%1").arg(tempDir.errorString()));
    }
    const QString outputPath = tempDir.filePath(QStringLiteral("converted.png"));
    QProcess process;
    process.setProgram(ffmpeg);
    process.setArguments({
        QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-nostdin"), QStringLiteral("-y"),
        QStringLiteral("-i"), sourcePath,
        QStringLiteral("-frames:v"), QStringLiteral("1"),
        QStringLiteral("-f"), QStringLiteral("image2"),
        QStringLiteral("-c:v"), QStringLiteral("png"), outputPath,
    });
    process.start();
    if (!process.waitForStarted(3000)) {
        return fail(QStringLiteral("无法启动 ffmpeg：%1").arg(process.errorString()));
    }
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished(2000);
        return fail(QStringLiteral("ffmpeg 转换图片超时"));
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString detail = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
        return fail(detail.isEmpty()
                        ? QStringLiteral("ffmpeg 转换图片失败（退出码 %1）").arg(process.exitCode())
                        : QStringLiteral("ffmpeg 转换图片失败：%1").arg(detail));
    }
    QString validateError;
    if (!SkinStore::validatePngFile(outputPath, &validateError)) {
        return fail(QStringLiteral("转换后的 PNG 无效：%1").arg(validateError));
    }
    QFile file(outputPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("无法读取转换后的 PNG：%1").arg(file.errorString()));
    }
    const QByteArray bytes = file.readAll();
    file.close();
    if (bytes.isEmpty()) {
        return fail(QStringLiteral("转换后的 PNG 为空"));
    }
    result->pngBytes = bytes;
    result->fileName = info.completeBaseName() + QStringLiteral(".png");
    result->converted = true;
    return true;
}

/// 可在皮肤页中编辑的 fcitx5 classicui 颜色项。
/// syncRole 非 -1 时表示该键同时是图片组的填充色（保存/预览时会与配方 fill 同步）。
struct ColorSpec {
    const char *key;
    int syncRole;
};

const QList<ColorSpec> &colorSpecs()
{
    static const QList<ColorSpec> specs = {
        {"InputPanel/NormalColor", kRoleNone},
        {"InputPanel/HighlightColor", kRoleNone},
        {"InputPanel/HighlightBackgroundColor", kRoleNone},
        {"InputPanel/HighlightCandidateColor", kRoleNone},
        {"InputPanel/Background/Color", static_cast<int>(SkinImageRole::Panel)},
        {"InputPanel/Highlight/Color", static_cast<int>(SkinImageRole::Highlight)},
        {"Menu/NormalColor", kRoleNone},
        {"Menu/HighlightCandidateColor", kRoleNone},
        {"Menu/Background/Color", static_cast<int>(SkinImageRole::MenuBackground)},
        {"Menu/Highlight/Color", static_cast<int>(SkinImageRole::MenuHighlight)},
    };
    return specs;
}

Dtk::Widget::DLabel *makeHeading(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T4, QFont::DemiBold);
    return label;
}

Dtk::Widget::DLabel *makeSectionLabel(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T6, QFont::DemiBold);
    return label;
}

Dtk::Widget::DLabel *makeDescription(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTips);
    label->setWordWrap(true);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

Dtk::Widget::DLabel *makeValue(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

/// 颜色色块按钮图标：透明色用棋盘格表示，并加双色描边以同时适配浅色/深色主题。
QIcon makeColorSwatchIcon(const QColor &color)
{
    QPixmap pixmap(32, 20);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF rect(1.5, 1.5, pixmap.width() - 3.0, pixmap.height() - 3.0);
    painter.setPen(Qt::NoPen);
    if (color.alpha() == 0) {
        painter.save();
        painter.setClipRect(rect);
        const int cell = 4;
        for (int y = 0; y < pixmap.height(); y += cell) {
            for (int x = 0; x < pixmap.width(); x += cell) {
                const bool odd = ((x / cell) + (y / cell)) % 2 != 0;
                painter.fillRect(x, y, cell, cell, odd ? QColor(0xcc, 0xcc, 0xcc) : QColor(0x77, 0x77, 0x77));
            }
        }
        painter.restore();
    } else {
        painter.setBrush(color);
        painter.drawRoundedRect(rect, 4, 4);
    }
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(0, 0, 0, 120), 1));
    painter.drawRoundedRect(rect, 4, 4);
    painter.setPen(QPen(QColor(255, 255, 255, 110), 1));
    painter.drawRoundedRect(rect.adjusted(1, 1, -1, -1), 3, 3);
    painter.end();
    return QIcon(pixmap);
}

// ----- 颜色/边距读取（与 skin_theme 规范化值一致） -----

QColor colorOf(const SkinTheme &theme, const QString &key, const QColor &fallback)
{
    const QString value = theme.value(key).trimmed();
    if (value.isEmpty()) {
        return fallback;
    }
    const QColor color = SkinTheme::toColor(value);
    return color.isValid() ? color : fallback;
}

int intOf(const SkinTheme &theme, const QString &key, int fallback)
{
    bool ok = false;
    const int value = theme.value(key).toInt(&ok);
    return ok ? value : fallback;
}

SkinBox boxOf(const SkinTheme &theme, const QString &prefix)
{
    SkinBox box;
    box.left = intOf(theme, prefix + QStringLiteral("Left"), 0);
    box.right = intOf(theme, prefix + QStringLiteral("Right"), 0);
    box.top = intOf(theme, prefix + QStringLiteral("Top"), 0);
    box.bottom = intOf(theme, prefix + QStringLiteral("Bottom"), 0);
    return box;
}

// ----- 预览绘制基础 -----

/// 九宫格绘制：按边距保留四角，拉伸边与中心。
void drawNineSlice(QPainter &painter, const QRectF &target, const QImage &image, const SkinBox &margin)
{
    if (image.isNull() || target.width() <= 0 || target.height() <= 0) {
        return;
    }
    const int iw = image.width();
    const int ih = image.height();
    const int l = qBound(0, margin.left, iw / 2);
    const int r = qBound(0, margin.right, iw / 2);
    const int t = qBound(0, margin.top, ih / 2);
    const int b = qBound(0, margin.bottom, ih / 2);
    const qreal tw = target.width();
    const qreal th = target.height();
    const qreal dl = qBound(0.0, double(l), tw / 2.0);
    const qreal dr = qBound(0.0, double(r), tw / 2.0);
    const qreal dt = qBound(0.0, double(t), th / 2.0);
    const qreal db = qBound(0.0, double(b), th / 2.0);
    const qreal sx[4] = {0.0, double(l), double(iw - r), double(iw)};
    const qreal sy[4] = {0.0, double(t), double(ih - b), double(ih)};
    const qreal dx[4] = {target.left(), target.left() + dl, target.right() - dr, target.right()};
    const qreal dy[4] = {target.top(), target.top() + dt, target.bottom() - db, target.bottom()};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            const QRectF src(sx[col], sy[row], sx[col + 1] - sx[col], sy[row + 1] - sy[row]);
            const QRectF dst(dx[col], dy[row], dx[col + 1] - dx[col], dy[row + 1] - dy[row]);
            if (src.width() <= 0 || src.height() <= 0 || dst.width() <= 0 || dst.height() <= 0) {
                continue;
            }
            painter.drawImage(dst, image, src);
        }
    }
}

/// 原生符号回退：无图片时用矢量图形绘制翻页箭头/勾选/子菜单箭头。
void drawSymbol(QPainter &painter, const QRectF &rect, SkinImageRole role, const QColor &color)
{
    if (color.alpha() == 0) {
        return;
    }
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    const QPointF center = rect.center();
    const qreal w = rect.width();
    const qreal h = rect.height();
    switch (role) {
    case SkinImageRole::PrevPage: {
        QPainterPath path;
        path.moveTo(center.x() - w * 0.22, center.y());
        path.lineTo(center.x() + w * 0.20, center.y() - h * 0.30);
        path.lineTo(center.x() + w * 0.20, center.y() + h * 0.30);
        path.closeSubpath();
        painter.drawPath(path);
        break;
    }
    case SkinImageRole::NextPage: {
        QPainterPath path;
        path.moveTo(center.x() + w * 0.22, center.y());
        path.lineTo(center.x() - w * 0.20, center.y() - h * 0.30);
        path.lineTo(center.x() - w * 0.20, center.y() + h * 0.30);
        path.closeSubpath();
        painter.drawPath(path);
        break;
    }
    case SkinImageRole::SubMenu: {
        QPainterPath path;
        path.moveTo(rect.left() + w * 0.32, rect.top() + h * 0.18);
        path.lineTo(rect.left() + w * 0.32, rect.top() + h * 0.82);
        path.lineTo(rect.left() + w * 0.78, center.y());
        path.closeSubpath();
        painter.drawPath(path);
        break;
    }
    case SkinImageRole::CheckBox: {
        QPen pen(color);
        pen.setWidthF(qMax(1.4, w * 0.14));
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        QPainterPath path;
        path.moveTo(rect.left() + w * 0.18, rect.top() + h * 0.52);
        path.lineTo(rect.left() + w * 0.42, rect.top() + h * 0.76);
        path.lineTo(rect.left() + w * 0.82, rect.top() + h * 0.26);
        painter.drawPath(path);
        break;
    }
    default:
        break;
    }
    painter.restore();
}

/// 按角色绘制其背景/符号：优先使用已生成的图片（九宫格或等比缩放），
/// 否则按原生颜色/边框或矢量符号回退。
void drawRole(QPainter &painter, const QRectF &rect, SkinImageRole role, const SkinTheme &theme,
              const std::array<QImage, kSkinImageRoleCount> &images)
{
    const QImage &image = images[static_cast<size_t>(role)];
    const bool symbol = role == SkinImageRole::PrevPage || role == SkinImageRole::NextPage
                        || role == SkinImageRole::CheckBox || role == SkinImageRole::SubMenu;
    const QString group = skinRoleGroupPath(role);
    if (symbol) {
        if (!image.isNull()) {
            const qreal side = qMin(rect.width(), rect.height());
            const QRectF dst(rect.center().x() - side / 2.0, rect.center().y() - side / 2.0, side, side);
            painter.drawImage(dst, image);
            return;
        }
        const QColor color = (role == SkinImageRole::PrevPage || role == SkinImageRole::NextPage)
                                 ? colorOf(theme, QStringLiteral("InputPanel/NormalColor"), QColor(0, 0, 0, 255))
                                 : colorOf(theme, group + QStringLiteral("/Color"), QColor(0, 0, 0, 255));
        drawSymbol(painter, rect, role, color);
        return;
    }
    if (!image.isNull()) {
        drawNineSlice(painter, rect, image, boxOf(theme, skinRoleMarginPrefix(role)));
        return;
    }
    // 原生（或生成/自定义失败）回退：纯色矩形 + 边框；
    const QColor fill = colorOf(theme, group + QStringLiteral("/Color"), QColor(255, 255, 255, 255));
    const QColor border = colorOf(theme, group + QStringLiteral("/BorderColor"), QColor(0, 0, 0, 0));
    const int borderWidth = intOf(theme, group + QStringLiteral("/BorderWidth"), 0);
    if (fill.alpha() > 0) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRect(rect);
        painter.setBrush(Qt::NoBrush);
    }
    if (borderWidth > 0 && border.alpha() > 0) {
        painter.setPen(QPen(border, borderWidth));
        painter.setBrush(Qt::NoBrush);
        const qreal inset = borderWidth / 2.0;
        painter.drawRect(rect.adjusted(inset, inset, -inset, -inset));
    }
}

void setBoxValues(SkinTheme &theme, const QString &prefix, int left, int right, int top, int bottom)
{
    theme.setValue(prefix + QStringLiteral("Left"), QString::number(left));
    theme.setValue(prefix + QStringLiteral("Right"), QString::number(right));
    theme.setValue(prefix + QStringLiteral("Top"), QString::number(top));
    theme.setValue(prefix + QStringLiteral("Bottom"), QString::number(bottom));
}

/// 与 core 的 applyRoleVisuals 语义一致：把图片组的可见字段投影到主题。
/// 仅用于离线预览的内存副本（不落盘）；保存时由 SkinStore 自行物化。
void projectRoleVisuals(SkinTheme &theme, SkinImageRole role, const SkinRoleRecipe &recipe, SkinImageMode mode,
                        const QString &imageName)
{
    const QString group = skinRoleGroupPath(role);
    if (mode == SkinImageMode::Native) {
        theme.setValue(skinRoleImageKey(role), QString());
        return;
    }
    theme.setValue(skinRoleImageKey(role), imageName);
    if (role != SkinImageRole::PrevPage && role != SkinImageRole::NextPage) {
        theme.setValue(group + QStringLiteral("/Color"), SkinTheme::normalizeColor(recipe.fill));
        theme.setValue(group + QStringLiteral("/BorderColor"), SkinTheme::normalizeColor(recipe.border));
        theme.setValue(group + QStringLiteral("/BorderWidth"), QString::number(recipe.borderWidth));
    }
    const SkinRoleGeometry g = skinRoleGeometry(role, recipe);
    switch (role) {
    case SkinImageRole::Panel:
        setBoxValues(theme, group + QStringLiteral("/Margin/"), g.margin, g.margin, g.margin, g.margin);
        setBoxValues(theme, QStringLiteral("InputPanel/ShadowMargin/"), g.shadowL, g.shadowR, g.shadowT, g.shadowB);
        break;
    case SkinImageRole::Highlight:
    case SkinImageRole::MenuBackground:
    case SkinImageRole::MenuHighlight:
        setBoxValues(theme, group + QStringLiteral("/Margin/"), g.margin, g.margin, g.margin, g.margin);
        break;
    case SkinImageRole::PrevPage:
    case SkinImageRole::NextPage:
        setBoxValues(theme, group + QStringLiteral("/ClickMargin/"), 2, 2, 2, 2);
        break;
    case SkinImageRole::CheckBox:
    case SkinImageRole::SubMenu:
        break;
    }
}

bool sameCustomImage(const SkinCustomImage &a, const SkinCustomImage &b)
{
    return a.data == b.data && a.sourcePath == b.sourcePath && a.fileName == b.fileName;
}

bool draftsEqual(const SkinDraft &a, const SkinDraft &b)
{
    if (a.theme != b.theme || a.recipes != b.recipes || a.modes != b.modes) {
        return false;
    }
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        if (!sameCustomImage(a.customImages[static_cast<size_t>(i)], b.customImages[static_cast<size_t>(i)])) {
            return false;
        }
    }
    return true;
}

bool roleDraftDiffers(const SkinDraft &a, const SkinDraft &b, int role)
{
    const auto index = static_cast<size_t>(role);
    return a.modes[index] != b.modes[index] || a.recipes.roles[index] != b.recipes.roles[index]
           || !sameCustomImage(a.customImages[index], b.customImages[index]);
}

} // namespace

// ---------------------------------------------------------------------------
// 构造与界面
// ---------------------------------------------------------------------------

SkinPage::SkinPage(const XdgPaths &paths, bool offline, QWidget *parent)
    : SettingsPage(parent), paths_(paths), offline_(offline), background_(paths)
{
    setObjectName(QStringLiteral("skinPage"));
    store_ = std::make_unique<SkinStore>(paths_, framework_);
    setupUi();
    refresh();
}

SkinPage::~SkinPage() = default;

void SkinPage::setupUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(10);

    auto *header = new QHBoxLayout;
    header->setSpacing(8);
    heading_ = makeHeading(tr("皮肤"), this);
    header->addWidget(heading_);
    header->addStretch(1);
    reloadBtn_ = new Dtk::Widget::DPushButton(tr("重新读取"), this);
    reloadBtn_->setObjectName(QStringLiteral("skinReloadButton"));
    reloadBtn_->setToolTip(tr("重新读取主题与当前绑定；未保存的编辑会被丢弃"));
    header->addWidget(reloadBtn_);
    root->addLayout(header);

    summaryLabel_ = makeValue(QStringLiteral("—"), this);
    summaryLabel_->setObjectName(QStringLiteral("skinSummary"));
    summaryLabel_->setWordWrap(false);
    summaryLabel_->setForegroundRole(DPalette::TextTips);
    root->addWidget(summaryLabel_);

    blockerNote_ = makeDescription(QString(), this);
    blockerNote_->setObjectName(QStringLiteral("skinBlockerNote"));
    blockerNote_->setForegroundRole(DPalette::TextWarning);
    blockerNote_->setVisible(false);
    root->addWidget(blockerNote_);

    externalNote_ = makeDescription(QString(), this);
    externalNote_->setObjectName(QStringLiteral("skinExternalNote"));
    externalNote_->setForegroundRole(DPalette::TextWarning);
    externalNote_->setVisible(false);
    root->addWidget(externalNote_);

    // ----- 主题与预览（双栏） -----
    auto *mainRow = new QHBoxLayout;
    mainRow->setSpacing(12);
    auto *leftColumn = new QVBoxLayout;
    leftColumn->setSpacing(6);

    list_ = new Dtk::Widget::DListView(this);
    list_->setObjectName(QStringLiteral("skinList"));
    list_->setModel(new QStandardItemModel(list_));
    list_->setItemDelegate(new Dtk::Widget::DStyledItemDelegate(list_));
    list_->setAccessibleName(tr("主题列表"));
    list_->setAccessibleDescription(tr("选择要预览、应用或编辑的经典界面主题"));
    list_->setFrameShape(QFrame::NoFrame);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    list_->setUniformItemSizes(true);
    list_->setItemSize(QSize(600, kListRowHeight));
    list_->setItemMargins(QMargins(6, 0, 6, 0));
    list_->setItemSpacing(2);
    list_->setItemRadius(8);
    list_->setBackgroundType(static_cast<DStyledItemDelegate::BackgroundType>(
        DStyledItemDelegate::RoundedBackground | DStyledItemDelegate::NoNormalState));
    list_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    list_->setFixedHeight(196);
    list_->viewport()->installEventFilter(this);
    leftColumn->addWidget(list_);

    infoLabel_ = makeValue(QStringLiteral("—"), this);
    infoLabel_->setObjectName(QStringLiteral("skinInfo"));
    infoLabel_->setForegroundRole(DPalette::TextTips);
    infoLabel_->setWordWrap(false);
    infoLabel_->setElideMode(Qt::ElideRight);
    leftColumn->addWidget(infoLabel_);
    leftColumn->addStretch(1);
    mainRow->addLayout(leftColumn, 1);

    // 预览面板（放在主题列表右侧，保持首屏可见）
    auto *previewFrame = new Dtk::Widget::DFrame(this);
    previewFrame->setObjectName(QStringLiteral("skinPreviewFrame"));
    previewFrame->setFrameRounded(true);
    previewFrame->setBackgroundRole(DPalette::ItemBackground);
    auto *previewLayout = new QVBoxLayout(previewFrame);
    previewLayout->setContentsMargins(16, 10, 16, 10);
    previewLayout->setSpacing(6);
    previewLayout->addWidget(makeSectionLabel(tr("预览"), previewFrame));
    previewLabel_ = new Dtk::Widget::DLabel(tr("选择主题查看预览"), previewFrame);
    previewLabel_->setObjectName(QStringLiteral("skinPreview"));
    previewLabel_->setAlignment(Qt::AlignCenter);
    previewLabel_->setFixedSize(kPreviewLabelWidth, kPreviewLabelHeight);
    previewLayout->addWidget(previewLabel_);
    previewNote_ = makeDescription(QString(), previewFrame);
    previewNote_->setObjectName(QStringLiteral("skinPreviewNote"));
    previewNote_->setForegroundRole(DPalette::TextWarning);
    previewNote_->setVisible(false);
    previewLayout->addWidget(previewNote_);
    mainRow->addWidget(previewFrame, 0, Qt::AlignTop);
    root->addLayout(mainRow);

    auto *actionRow1 = new QHBoxLayout;
    actionRow1->setSpacing(10);
    applyBtn_ = new Dtk::Widget::DSuggestButton(tr("应用"), this);
    applyBtn_->setObjectName(QStringLiteral("skinApplyButton"));
    const QString pairText = tr("跟随系统深浅色");
    pairLabel_ = new Dtk::Widget::DLabel(pairText, this);
    pairLabel_->setObjectName(QStringLiteral("skinPairLabel"));
    DFontSizeManager::instance()->bind(pairLabel_, DFontSizeManager::T8);
    pairCheck_ = new Dtk::Widget::DSwitchButton(this);
    pairCheck_->setObjectName(QStringLiteral("skinPairCheck"));
    pairCheck_->setAccessibleName(pairText);
    const QString pairTip = tr("按浅色/深色主题配对应用，并跟随系统深浅色切换。");
    pairCheck_->setToolTip(pairTip);
    pairCheck_->setAccessibleDescription(pairTip);
    actionRow1->addWidget(applyBtn_);
    actionRow1->addSpacing(8);
    actionRow1->addWidget(pairLabel_);
    actionRow1->addWidget(pairCheck_);
    actionRow1->addStretch(1);
    root->addLayout(actionRow1);

    auto *actionRow2 = new QHBoxLayout;
    actionRow2->setSpacing(8);
    copyBtn_ = new Dtk::Widget::DPushButton(tr("创建副本"), this);
    copyBtn_->setObjectName(QStringLiteral("skinCopyButton"));
    importBtn_ = new Dtk::Widget::DPushButton(tr("导入…"), this);
    importBtn_->setObjectName(QStringLiteral("skinImportButton"));
    exportBtn_ = new Dtk::Widget::DPushButton(tr("导出…"), this);
    exportBtn_->setObjectName(QStringLiteral("skinExportButton"));
    resetBtn_ = new Dtk::Widget::DPushButton(tr("重置"), this);
    resetBtn_->setObjectName(QStringLiteral("skinResetButton"));
    deleteBtn_ = new Dtk::Widget::DWarningButton(this);
    deleteBtn_->setText(tr("删除"));
    deleteBtn_->setObjectName(QStringLiteral("skinDeleteButton"));
    actionRow2->addWidget(copyBtn_);
    actionRow2->addWidget(importBtn_);
    actionRow2->addWidget(exportBtn_);
    actionRow2->addWidget(resetBtn_);
    actionRow2->addWidget(deleteBtn_);
    actionRow2->addStretch(1);
    root->addLayout(actionRow2);

    // ----- 自定义主题（折叠高级编辑） -----
    auto *editorDrawer = new Dtk::Widget::DArrowLineDrawer(this);
    editorDrawer->setObjectName(QStringLiteral("skinEditorFrame"));
    editorDrawer->setTitle(tr("自定义主题"));
    editorDrawer->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);

    auto *editorContent = new QWidget(editorDrawer);
    auto *editorLayout = new QVBoxLayout(editorContent);
    // 右侧留 2px 给 DDrawer 边框/内容盒，避免抽屉内控件贴边越界。
    editorLayout->setContentsMargins(0, 4, 2, 4);
    editorLayout->setSpacing(8);

    editNote_ = makeDescription(QString(), editorContent);
    editNote_->setObjectName(QStringLiteral("skinEditNote"));
    editorLayout->addWidget(editNote_);

    editorLayout->addWidget(makeSectionLabel(tr("图片组"), editorContent));
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(6);
    grid->setColumnStretch(4, 1);

    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        auto *name = new Dtk::Widget::DLabel(roleDisplayName(i), editorContent);
        name->setObjectName(QStringLiteral("skinRoleName%1").arg(i));
        name->setToolTip(tr("theme.conf 配置节：%1").arg(skinRoleGroupPath(role)));
        grid->addWidget(name, i, 0);

        auto *combo = new Dtk::Widget::DComboBox(editorContent);
        combo->setObjectName(QStringLiteral("skinRoleMode%1").arg(i));
        combo->addItem(modeDisplayName(SkinImageMode::Generated));
        combo->addItem(modeDisplayName(SkinImageMode::Native));
        combo->addItem(modeDisplayName(SkinImageMode::Custom));
        combo->setMinimumWidth(120);
        combo->setAccessibleName(tr("%1的模式").arg(roleDisplayName(i)));
        grid->addWidget(combo, i, 1);
        roleMode_[static_cast<size_t>(i)] = combo;

        auto *pngBtn = new Dtk::Widget::DPushButton(tr("选择图片…"), editorContent);
        pngBtn->setObjectName(QStringLiteral("skinRolePng%1").arg(i));
        pngBtn->setAccessibleName(tr("为%1选择图片").arg(roleDisplayName(i)));
        grid->addWidget(pngBtn, i, 2);
        rolePngBtn_[static_cast<size_t>(i)] = pngBtn;

        auto *resetBtn = new Dtk::Widget::DPushButton(tr("重置"), editorContent);
        resetBtn->setObjectName(QStringLiteral("skinRoleReset%1").arg(i));
        resetBtn->setAccessibleName(tr("重置图片组：%1").arg(roleDisplayName(i)));
        grid->addWidget(resetBtn, i, 3);
        roleResetBtn_[static_cast<size_t>(i)] = resetBtn;

        auto *state = new Dtk::Widget::DLabel(QStringLiteral("—"), editorContent);
        state->setObjectName(QStringLiteral("skinRoleState%1").arg(i));
        state->setForegroundRole(DPalette::TextTips);
        state->setTextFormat(Qt::PlainText);
        state->setWordWrap(false);
        state->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        DFontSizeManager::instance()->bind(state, DFontSizeManager::T8);
        grid->addWidget(state, i, 4);
        roleState_[static_cast<size_t>(i)] = state;

        connect(static_cast<QComboBox *>(combo),
                static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
                this, [this, i](int index) { onRoleModeChanged(i, index); });
        connect(pngBtn, &QPushButton::clicked, this, [this, i]() { chooseRolePng(i); });
        connect(resetBtn, &QPushButton::clicked, this, [this, i]() { resetRole(i); });
    }
    editorLayout->addLayout(grid);

    // ----- 颜色 -----
    auto *colorFrame = new QWidget(editorContent);
    colorFrame->setObjectName(QStringLiteral("skinColorFrame"));
    auto *colorLayout = new QVBoxLayout(colorFrame);
    colorLayout->setContentsMargins(0, 4, 0, 0);
    colorLayout->setSpacing(6);

    auto *colorHeader = new QHBoxLayout;
    colorHeader->setSpacing(10);
    colorHeader->addWidget(makeSectionLabel(tr("颜色"), colorFrame));
    colorHeader->addStretch(1);
    colorResetAllBtn_ = new Dtk::Widget::DPushButton(tr("重置全部"), colorFrame);
    colorResetAllBtn_->setObjectName(QStringLiteral("skinColorResetAllButton"));
    colorResetAllBtn_->setToolTip(tr("把全部颜色恢复为读取主题时的值（尚未保存）"));
    colorHeader->addWidget(colorResetAllBtn_);
    colorLayout->addLayout(colorHeader);

    auto *colorColumns = new QHBoxLayout;
    colorColumns->setSpacing(24);
    auto *colorLeft = new QGridLayout;
    auto *colorRight = new QGridLayout;
    for (QGridLayout *g : {colorLeft, colorRight}) {
        g->setHorizontalSpacing(8);
        g->setVerticalSpacing(6);
        g->setColumnStretch(0, 1);
    }

    const QList<ColorSpec> &specs = colorSpecs();
    colorEdits_.clear();
    colorSwatchBtns_.clear();
    colorResetBtns_.clear();
    for (int i = 0; i < specs.size(); ++i) {
        const QString key = QString::fromLatin1(specs.at(i).key);
        const QString name = colorDisplayName(i);
        QGridLayout *target = i < 5 ? colorLeft : colorRight;
        const int row = i % 5;

        auto *nameLabel = new Dtk::Widget::DLabel(name, colorFrame);
        nameLabel->setObjectName(QStringLiteral("skinColorName%1").arg(i));
        nameLabel->setToolTip(tr("主题键：%1").arg(key));
        target->addWidget(nameLabel, row, 0);

        auto *swatch = new Dtk::Widget::DPushButton(colorFrame);
        swatch->setObjectName(QStringLiteral("skinColorSwatch%1").arg(i));
        swatch->setFixedSize(40, 26);
        swatch->setIconSize(QSize(32, 20));
        swatch->setToolTip(tr("选择颜色：%1").arg(name));
        swatch->setAccessibleName(tr("选择颜色：%1").arg(name));
        swatch->setAccessibleDescription(tr("主题键：%1").arg(key));
        target->addWidget(swatch, row, 1);
        colorSwatchBtns_.append(swatch);

        auto *edit = new Dtk::Widget::DLineEdit(colorFrame);
        edit->setObjectName(QStringLiteral("skinColorEdit%1").arg(i));
        edit->setPlaceholderText(QStringLiteral("#rrggbbaa"));
        edit->setMinimumWidth(108);
        edit->setMaximumWidth(118);
        edit->setToolTip(tr("输入 #RRGGBB 或 #RRGGBBAA，例如 #112233 或 #112233ff。"));
        edit->setAccessibleName(tr("%1（十六进制）").arg(name));
        edit->setAccessibleDescription(tr("主题键：%1").arg(key));
        target->addWidget(edit, row, 2);
        colorEdits_.append(edit);

        auto *resetBtn = new Dtk::Widget::DPushButton(tr("重置"), colorFrame);
        resetBtn->setObjectName(QStringLiteral("skinColorReset%1").arg(i));
        resetBtn->setToolTip(tr("恢复为读取主题时的值（尚未保存）"));
        resetBtn->setAccessibleName(tr("重置颜色：%1").arg(name));
        target->addWidget(resetBtn, row, 3);
        colorResetBtns_.append(resetBtn);

        connect(swatch, &QPushButton::clicked, this, [this, i]() { chooseColor(i); });
        connect(resetBtn, &QPushButton::clicked, this, [this, i]() { resetColor(i); });
        connect(edit, &DLineEdit::textChanged, this, [this, i](const QString &text) { onColorTextChanged(i, text); });
    }
    colorColumns->addLayout(colorLeft, 1);
    colorColumns->addLayout(colorRight, 1);
    colorLayout->addLayout(colorColumns);

    colorError_ = makeDescription(QString(), colorFrame);
    colorError_->setObjectName(QStringLiteral("skinColorError"));
    colorError_->setForegroundRole(DPalette::TextWarning);
    colorError_->setTextFormat(Qt::PlainText);
    colorError_->setVisible(false);
    colorLayout->addWidget(colorError_);
    editorLayout->addWidget(colorFrame);

    auto *saveRow = new QHBoxLayout;
    saveRow->setSpacing(10);
    const QString saveApplyText = tr("保存后立即应用");
    saveApplyLabel_ = new Dtk::Widget::DLabel(saveApplyText, editorContent);
    saveApplyLabel_->setObjectName(QStringLiteral("skinSaveApplyLabel"));
    DFontSizeManager::instance()->bind(saveApplyLabel_, DFontSizeManager::T8);
    saveApplyCheck_ = new Dtk::Widget::DSwitchButton(editorContent);
    saveApplyCheck_->setObjectName(QStringLiteral("skinSaveApplyCheck"));
    saveApplyCheck_->setAccessibleName(saveApplyText);
    const QString saveApplyTip = tr("保存并设为当前主题，随后重载输入法皮肤配置。");
    saveApplyCheck_->setToolTip(saveApplyTip);
    saveApplyCheck_->setAccessibleDescription(saveApplyTip);
    saveBtn_ = new Dtk::Widget::DSuggestButton(tr("保存"), editorContent);
    saveBtn_->setObjectName(QStringLiteral("skinSaveButton"));
    saveRow->addWidget(saveApplyLabel_);
    saveRow->addWidget(saveApplyCheck_);
    saveRow->addStretch(1);
    saveRow->addWidget(saveBtn_);
    editorLayout->addLayout(saveRow);

    // 与模糊音抽屉一致：使用 AlignLeft，规避 DDrawer 默认居中对齐在宽度变化后
    // 留下的水平偏移，防止内容整体右移/裁出抽屉。
    editorDrawer->setContent(editorContent, Qt::AlignLeft);
    editorDrawer->setExpand(false);
    root->addWidget(editorDrawer);

    // ----- 屏幕键盘背景（Onboard） -----
    auto *onboardFrame = new Dtk::Widget::DFrame(this);
    onboardFrame->setObjectName(QStringLiteral("skinOnboardFrame"));
    onboardFrame->setFrameRounded(true);
    onboardFrame->setBackgroundRole(DPalette::ItemBackground);
    onboardFrame->setToolTip(tr("仅对经 T9 入口启动的 Onboard 生效；修改后需重启 Onboard。"));
    auto *onboardLayout = new QVBoxLayout(onboardFrame);
    onboardLayout->setContentsMargins(16, 10, 16, 10);
    onboardLayout->setSpacing(8);
    onboardLayout->addWidget(makeSectionLabel(tr("屏幕键盘背景"), onboardFrame));
    auto *onboardRow = new QHBoxLayout;
    onboardRow->setSpacing(12);
    onboardPreview_ = new Dtk::Widget::DLabel(onboardFrame);
    onboardPreview_->setObjectName(QStringLiteral("skinOnboardPreview"));
    onboardPreview_->setAlignment(Qt::AlignCenter);
    onboardPreview_->setFixedSize(kOnboardPreviewWidth, kOnboardPreviewHeight);
    onboardPreview_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    onboardPreview_->setTextFormat(Qt::PlainText);
    onboardRow->addWidget(onboardPreview_);
    auto *onboardText = new QVBoxLayout;
    onboardText->setSpacing(8);
    onboardStatusLabel_ = makeValue(QString(), onboardFrame);
    onboardStatusLabel_->setObjectName(QStringLiteral("skinOnboardStatus"));
    onboardText->addWidget(onboardStatusLabel_);
    auto *onboardButtons = new QHBoxLayout;
    onboardButtons->setSpacing(8);
    onboardChooseBtn_ = new Dtk::Widget::DPushButton(tr("选择图片…"), onboardFrame);
    onboardChooseBtn_->setObjectName(QStringLiteral("skinOnboardChooseButton"));
    onboardClearBtn_ = new Dtk::Widget::DPushButton(tr("清除"), onboardFrame);
    onboardClearBtn_->setObjectName(QStringLiteral("skinOnboardClearButton"));
    onboardButtons->addWidget(onboardChooseBtn_);
    onboardButtons->addWidget(onboardClearBtn_);
    onboardButtons->addStretch(1);
    onboardText->addLayout(onboardButtons);
    onboardText->addStretch(1);
    onboardRow->addLayout(onboardText, 1);
    onboardLayout->addLayout(onboardRow);
    root->addWidget(onboardFrame);

    resultLabel_ = makeValue(QString(), this);
    resultLabel_->setObjectName(QStringLiteral("skinResult"));
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);
    root->addStretch(1);

    // ----- 信号 -----
    connect(list_->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &current, const QModelIndex &) {
                selectRow(current.isValid() ? current.row() : -1);
            });
    connect(applyBtn_, &QPushButton::clicked, this, [this]() { applySelected(); });
    connect(copyBtn_, &QPushButton::clicked, this, [this]() { copySelected(); });
    connect(deleteBtn_, &QPushButton::clicked, this, [this]() { deleteSelected(); });
    connect(resetBtn_, &QPushButton::clicked, this, [this]() { resetSelected(); });
    connect(importBtn_, &QPushButton::clicked, this, [this]() { importTheme(); });
    connect(exportBtn_, &QPushButton::clicked, this, [this]() { exportSelected(); });
    connect(saveBtn_, &QPushButton::clicked, this, [this]() { saveEdited(); });
    connect(reloadBtn_, &QPushButton::clicked, this, [this]() {
        emitMessage(tr("正在重新读取…"), true);
        refresh();
        emitMessage(tr("已重新读取"), true);
    });
    connect(pairCheck_, &QAbstractButton::toggled, this, [this](bool) { updateActionStates(); });
    connect(colorResetAllBtn_, &QPushButton::clicked, this, [this]() { resetAllColors(); });
    connect(onboardChooseBtn_, &QPushButton::clicked, this, [this]() { chooseOnboardPng(); });
    connect(onboardClearBtn_, &QPushButton::clicked, this, [this]() { clearOnboardBackground(); });
}

bool SkinPage::eventFilter(QObject *watched, QEvent *event)
{
    if (list_ && watched == list_->viewport() && event->type() == QEvent::Resize) {
        syncListItemSize();
    }
    return SettingsPage::eventFilter(watched, event);
}

void SkinPage::syncListItemSize()
{
    if (!list_) {
        return;
    }
    const int width = qMax(80, list_->viewport()->width());
    if (list_->itemSize().width() != width || list_->itemSize().height() != kListRowHeight) {
        list_->setItemSize(QSize(width, kListRowHeight));
    }
}

// ---------------------------------------------------------------------------
// 环境与刷新
// ---------------------------------------------------------------------------

void SkinPage::setEnvironment(const Environment &environment)
{
    environment_ = environment;
    const FcitxFramework framework = environment.activeFramework;
    if (!store_ || framework != framework_) {
        framework_ = framework;
        store_ = std::make_unique<SkinStore>(paths_, framework_);
        if (hasReloadHandler_) {
            store_->setReloadHandler(reloadHandler_);
        }
    }
    refresh();
}

void SkinPage::setReloadHandler(SkinReloadHandler handler)
{
    hasReloadHandler_ = true;
    reloadHandler_ = std::move(handler);
    if (store_) {
        store_->setReloadHandler(reloadHandler_);
    }
}

void SkinPage::refresh()
{
    library_ = store_->library();
    updateSummary();

    const bool blocked = !offline_ && !library_.blockers.isEmpty();
    blockerNote_->setVisible(blocked);
    if (blocked) {
        blockerNote_->setText(tr("当前环境无法写入主题"));
        blockerNote_->setToolTip(library_.blockers.join(QStringLiteral("；")));
    } else {
        blockerNote_->setText(QString());
        blockerNote_->setToolTip(QString());
    }

    QStringList notes;
    if (library_.hasExternalChanges) {
        notes << tr("主题文件已被外部修改，写入前会确认");
    }
    externalNote_->setVisible(!notes.isEmpty());
    externalNote_->setText(notes.join(QLatin1Char('\n')));
    if (!notes.isEmpty()) {
        QStringList tips;
        if (library_.hasExternalChanges)
            tips << (framework_ == FcitxFramework::Fcitx4
                         ? tr("受管主题或 fcitx-classic-ui.config 与登记值不一致，应用、保存、删除或重置前会请求确认")
                         : tr("受管主题或 classicui.conf 与登记值不一致，应用、保存、删除或重置前会请求确认"));
        tips << library_.warnings;
        externalNote_->setToolTip(tips.join(QLatin1Char('\n')));
    } else {
        externalNote_->setToolTip(QString());
    }

    rebuildList();
    refreshOnboard();
}

void SkinPage::updateSummary()
{
    auto displayNameForId = [this](const QString &id) {
        const QString clean = id.trimmed();
        if (clean.isEmpty())
            return tr("默认");
        for (const SkinPresetInfo &preset : library_.presets) {
            if (preset.id == clean)
                return !preset.nameZh.isEmpty() ? preset.nameZh : preset.nameEn;
        }
        for (const SkinThemeEntry &entry : library_.themes) {
            if (entry.id == clean) {
                if (!entry.nameZh.isEmpty())
                    return entry.nameZh;
                if (!entry.name.isEmpty())
                    return entry.name;
            }
        }
        return clean;
    };

    QString text;
    QString tip;
    if (framework_ == FcitxFramework::Fcitx4) {
        if (!library_.classicuiPresent) {
            text = tr("未找到 fcitx4 classic-ui 配置，使用默认皮肤");
        } else if (!library_.classicuiValid) {
            text = tr("fcitx-classic-ui.config 解析失败");
            tip = library_.classicuiError;
        } else {
            text = tr("当前：%1").arg(displayNameForId(library_.activeTheme));
            tip = tr("SkinType=%1").arg(library_.activeTheme.trimmed().isEmpty() ? tr("（未设置）")
                                                                               : library_.activeTheme);
        }
    } else if (!library_.classicuiPresent) {
        text = tr("未找到 classicui.conf，使用默认主题");
    } else if (!library_.classicuiValid) {
        text = tr("classicui.conf 解析失败");
        tip = library_.classicuiError;
    } else {
        const QString light = displayNameForId(library_.activeTheme);
        const QString dark = displayNameForId(library_.activeDarkTheme);
        if (library_.useDarkTheme)
            text = tr("当前：%1 / %2（跟随系统）").arg(light, dark);
        else
            text = tr("当前：%1").arg(light);
        tip = tr("Theme=%1 · DarkTheme=%2 · UseDarkTheme=%3")
                  .arg(library_.activeTheme.trimmed().isEmpty() ? tr("（未设置）") : library_.activeTheme,
                       library_.activeDarkTheme.trimmed().isEmpty() ? tr("（未设置）") : library_.activeDarkTheme,
                       library_.useDarkTheme ? tr("True") : tr("False"));
    }
    summaryLabel_->setText(text);
    summaryLabel_->setToolTip(tip);
}

void SkinPage::rebuildList()
{
    const SelectionKind previousKind = selectedKind_;
    const QString previousId = selectedId_;
    const int previousRow = selectedRow_;

    rows_.clear();
    auto *model = qobject_cast<QStandardItemModel *>(list_->model());
    {
        const QSignalBlocker selectionBlock(list_->selectionModel());
        if (model) {
            model->clear();
        }
        for (const SkinPresetInfo &preset : library_.presets) {
            RowRef ref;
            ref.kind = SelectionKind::Preset;
            ref.id = preset.id;
            rows_.append(ref);
            const QString name = !preset.nameZh.isEmpty() ? preset.nameZh : preset.nameEn;
            const bool currentPreset = (!library_.activeTheme.trimmed().isEmpty() && preset.id == library_.activeTheme)
                                       || (!library_.activeDarkTheme.trimmed().isEmpty() && preset.id == library_.activeDarkTheme);
            QString text = name + tr("（内置）");
            if (currentPreset)
                text += tr(" · 当前");
            auto *item = new Dtk::Widget::DStandardItem(text);
            item->setFontSize(DFontSizeManager::T8);
            item->setEditable(false);
            item->setTextColorRole(DPalette::TextTitle);
            const QString desc = !preset.descriptionZh.isEmpty() ? preset.descriptionZh : preset.descriptionEn;
            item->setToolTip(desc.isEmpty() ? tr("内置预设") : tr("内置预设\n%1").arg(desc));
            if (model)
                model->appendRow(item);
        }
        for (const SkinThemeEntry &entry : library_.themes) {
            RowRef ref;
            ref.kind = SelectionKind::Theme;
            ref.id = entry.id;
            rows_.append(ref);
            QString name = !entry.nameZh.isEmpty() ? entry.nameZh : entry.name;
            if (name.trimmed().isEmpty())
                name = entry.id;
            QString text = name;
            if (entry.active)
                text += tr(" · 当前");
            if (entry.activeDark)
                text += tr(" · 当前深色");
            if (!entry.complete)
                text += tr(" · 不可用");
            auto *item = new Dtk::Widget::DStandardItem(text);
            item->setFontSize(DFontSizeManager::T8);
            item->setEditable(false);
            item->setTextColorRole((!entry.complete || entry.externalChanged) ? DPalette::TextWarning
                                                                              : DPalette::TextTitle);
            QStringList tips;
            if (entry.managed)
                tips << tr("受管主题");
            else if (entry.source == SkinThemeSource::System)
                tips << tr("系统主题（只读）");
            else
                tips << tr("用户主题（只读）");
            if (!entry.descriptionZh.isEmpty())
                tips << entry.descriptionZh;
            else if (!entry.description.isEmpty())
                tips << entry.description;
            if (entry.externalChanged)
                tips << tr("检测到外部修改");
            if (!entry.complete && !entry.error.isEmpty())
                tips << entry.error;
            tips << entry.warnings;
            item->setToolTip(tips.join(QLatin1Char('\n')));
            if (model)
                model->appendRow(item);
        }
        syncListItemSize();
        // 主题列表高度随条目数量自适应（最少 3 行、最多 6 行，超出后滚动）。
        const int visibleRows = qBound(kListMinVisibleRows, rows_.size(), kListMaxVisibleRows);
        int rowHeight = list_->sizeHintForRow(0);
        if (rowHeight <= 0)
            rowHeight = kListRowHeight;
        list_->setFixedHeight(visibleRows * (rowHeight + 2) - 2);

        int target = -1;
        if (previousKind != SelectionKind::None) {
            for (int row = 0; row < rows_.size(); ++row) {
                if (rows_.at(row).kind == previousKind && rows_.at(row).id == previousId) {
                    target = row;
                    break;
                }
            }
        }
        if (target < 0 && previousRow >= 0 && previousRow < rows_.size())
            target = previousRow;
        if (target < 0 && !rows_.isEmpty())
            target = 0;
        if (target >= 0 && model) {
            const QModelIndex index = model->index(target, 0);
            list_->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
            list_->scrollTo(index);
        }
        selectRow(target);
    }
}

void SkinPage::selectRow(int row)
{
    if (row < 0 || row >= rows_.size()) {
        selectedKind_ = SelectionKind::None;
        selectedId_.clear();
        selectedRow_ = -1;
        draft_ = SkinDraft();
        loadedDraft_ = SkinDraft();
        themeDir_.clear();
        selectionError_.clear();
        selectionWarnings_.clear();
        editing_ = false;
        dirty_ = false;
        updateSelectionDetails();
        updateRoleEditors();
        updateColorEditors();
        updateActionStates();
        updatePreview();
        return;
    }
    selectedRow_ = row;
    const RowRef ref = rows_.at(row);
    selectedKind_ = ref.kind;
    selectedId_ = ref.id;
    loadSelectionData(ref);
    dirty_ = false;
    updateSelectionDetails();
    updateRoleEditors();
    updateColorEditors();
    updateActionStates();
    updatePreview();
}

bool SkinPage::selectById(SelectionKind kind, const QString &id)
{
    for (int row = 0; row < rows_.size(); ++row) {
        if (rows_.at(row).kind == kind && rows_.at(row).id == id) {
            const QModelIndex index = list_->model() ? list_->model()->index(row, 0) : QModelIndex();
            if (index.isValid()) {
                list_->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
                list_->scrollTo(index);
            }
            if (selectedKind_ != kind || selectedId_ != id || selectedRow_ != row) {
                selectRow(row);
            }
            return true;
        }
    }
    return false;
}

bool SkinPage::loadSelectionData(const RowRef &ref)
{
    draft_ = SkinDraft();
    loadedDraft_ = SkinDraft();
    themeDir_.clear();
    selectionError_.clear();
    selectionWarnings_.clear();
    editing_ = false;

    if (ref.kind == SelectionKind::Preset) {
        SkinTheme theme;
        SkinRecipeSet recipes;
        std::array<SkinImageMode, kSkinImageRoleCount> modes{};
        if (!skinPresetTheme(ref.id, &theme, &recipes, &modes)) {
            selectionError_ = tr("预设定义无效：%1").arg(ref.id);
            return false;
        }
        draft_.theme = theme;
        draft_.recipes = recipes;
        draft_.modes = modes;
        loadedDraft_ = draft_;
        return true;
    }
    if (ref.kind != SelectionKind::Theme) {
        return false;
    }

    const SkinThemeDataResult data = store_->themeData(ref.id);
    selectionWarnings_ = data.warnings;
    if (!data.ok) {
        selectionError_ = data.error;
        return false;
    }
    themeDir_ = data.path;
    draft_.theme = data.theme;
    draft_.recipes = data.recipes;
    draft_.modes = data.modes;
    if (data.managed) {
        const SkinDraftResult loaded = store_->loadDraft(ref.id);
        if (loaded.ok) {
            draft_ = loaded.draft;
            editing_ = true;
        } else if (!loaded.error.isEmpty()) {
            selectionWarnings_.append(loaded.error);
        }
        for (const QString &warning : loaded.warnings) {
            if (!warning.isEmpty() && !selectionWarnings_.contains(warning)) {
                selectionWarnings_.append(warning);
            }
        }
    }
    loadedDraft_ = draft_;
    return true;
}

// ---------------------------------------------------------------------------
// 选择与草稿辅助
// ---------------------------------------------------------------------------

const SkinThemeEntry *SkinPage::selectedEntry() const
{
    if (selectedKind_ != SelectionKind::Theme) {
        return nullptr;
    }
    for (const SkinThemeEntry &entry : library_.themes) {
        if (entry.id == selectedId_) {
            return &entry;
        }
    }
    return nullptr;
}

QString SkinPage::selectionDisplayName() const
{
    if (selectedKind_ == SelectionKind::Preset) {
        SkinPresetInfo info;
        if (skinFindPreset(selectedId_, &info)) {
            return !info.nameZh.isEmpty() ? info.nameZh : info.nameEn;
        }
        return selectedId_;
    }
    if (selectedKind_ == SelectionKind::Theme) {
        if (const SkinThemeEntry *entry = selectedEntry()) {
            if (!entry->nameZh.isEmpty()) {
                return entry->nameZh;
            }
            if (!entry->name.isEmpty()) {
                return entry->name;
            }
        }
    }
    return selectedId_;
}

QString SkinPage::roleDisplayName(int role) const
{
    switch (static_cast<SkinImageRole>(role)) {
    case SkinImageRole::Panel:
        return tr("输入面板背景");
    case SkinImageRole::Highlight:
        return tr("候选高亮");
    case SkinImageRole::PrevPage:
        return tr("上一页按钮");
    case SkinImageRole::NextPage:
        return tr("下一页按钮");
    case SkinImageRole::MenuBackground:
        return tr("菜单背景");
    case SkinImageRole::MenuHighlight:
        return tr("菜单高亮");
    case SkinImageRole::CheckBox:
        return tr("勾选标记");
    case SkinImageRole::SubMenu:
        return tr("子菜单箭头");
    }
    return tr("未知图片组");
}

QString SkinPage::modeDisplayName(SkinImageMode mode) const
{
    switch (mode) {
    case SkinImageMode::Generated:
        return tr("生成 PNG");
    case SkinImageMode::Native:
        return tr("原生");
    case SkinImageMode::Custom:
        return tr("自定义 PNG");
    }
    return tr("未知模式");
}

QString SkinPage::roleImageState(int role) const
{
    const auto index = static_cast<size_t>(role);
    const SkinImageRole imageRole = static_cast<SkinImageRole>(role);
    switch (draft_.modes[index]) {
    case SkinImageMode::Generated:
        return tr("已生成");
    case SkinImageMode::Native:
        return tr("原生样式");
    case SkinImageMode::Custom: {
        const SkinCustomImage &ci = draft_.customImages[index];
        if (!ci.fileName.isEmpty()) {
            return ci.fileName;
        }
        if (!ci.sourcePath.isEmpty()) {
            return QFileInfo(ci.sourcePath).fileName();
        }
        if (!ci.data.isEmpty()) {
            return tr("已选择");
        }
        const QString existing = draft_.theme.value(skinRoleImageKey(imageRole));
        return existing.isEmpty() ? tr("未选择图片") : existing;
    }
    }
    return QString();
}

bool SkinPage::canEditNow() const
{
    return editing_ && !offline_ && library_.writable;
}

bool SkinPage::draftDirty() const
{
    return editing_ && !draftsEqual(draft_, loadedDraft_);
}

bool SkinPage::roleDirty(int role) const
{
    return editing_ && roleDraftDiffers(draft_, loadedDraft_, role);
}

// ---------------------------------------------------------------------------
// 状态与按钮
// ---------------------------------------------------------------------------

void SkinPage::updateSelectionDetails()
{
    if (selectedKind_ == SelectionKind::None) {
        infoLabel_->setText(tr("选择一个主题查看预览"));
        infoLabel_->setToolTip(QString());
        return;
    }

    QStringList tips;
    QString kind;
    QString name = selectionDisplayName();
    if (selectedKind_ == SelectionKind::Preset) {
        kind = tr("内置预设");
        SkinPresetInfo info;
        if (skinFindPreset(selectedId_, &info)) {
            const QString desc = !info.descriptionZh.isEmpty() ? info.descriptionZh : info.descriptionEn;
            if (!desc.isEmpty())
                tips << desc;
        }
        if (library_.activeTheme == selectedId_ || library_.activeDarkTheme == selectedId_)
            tips << tr("当前绑定引用了此预设");
    } else if (const SkinThemeEntry *entry = selectedEntry()) {
        if (entry->managed)
            kind = tr("受管主题");
        else if (entry->source == SkinThemeSource::System)
            kind = tr("系统主题 · 只读");
        else
            kind = tr("用户主题 · 只读");
        const QString desc = !entry->descriptionZh.isEmpty() ? entry->descriptionZh : entry->description;
        if (!desc.isEmpty())
            tips << desc;
        if (entry->active)
            tips << (framework_ == FcitxFramework::Fcitx4 ? tr("当前绑定") : tr("当前浅色绑定"));
        if (entry->activeDark)
            tips << tr("当前深色绑定");
        if (entry->externalChanged)
            tips << tr("检测到外部修改");
        if (!entry->complete && !entry->error.isEmpty())
            tips << entry->error;
        tips << entry->warnings;
    }
    if (!selectionError_.isEmpty()) {
        kind = tr("不可用");
        tips << selectionError_;
    }
    tips << tr("ID：%1").arg(selectedId_);
    QString text = QStringLiteral("%1 · %2").arg(name, kind);
    if (!selectionError_.isEmpty())
        text = tr("%1 · 不可用").arg(name);
    infoLabel_->setText(text);
    infoLabel_->setToolTip(tips.join(QLatin1Char('\n')));
}

void SkinPage::updateRoleEditors()
{
    QString note;
    if (selectedKind_ == SelectionKind::None) {
        note = tr("选择受管主题后可编辑图片组与颜色");
    } else if (selectedKind_ == SelectionKind::Preset) {
        note = tr("内置预设为只读，创建副本后可编辑");
    } else if (const SkinThemeEntry *entry = selectedEntry(); entry && entry->managed) {
        if (editing_) {
            note = tr("修改仅保存在内存中，点击“保存”后写入");
        } else if (!selectionError_.isEmpty()) {
            note = tr("无法读取草稿：%1").arg(selectionError_);
        } else {
            note = tr("当前不可编辑");
        }
    } else {
        note = tr("只读主题，创建副本后可编辑");
    }
    editNote_->setText(note);

    const bool editable = canEditNow();
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const auto index = static_cast<size_t>(i);
        auto *combo = roleMode_[index];
        if (combo) {
            const QSignalBlocker blocker(combo);
            const int target = draft_.modes[index] == SkinImageMode::Generated
                                   ? 0
                                   : (draft_.modes[index] == SkinImageMode::Native ? 1 : 2);
            if (combo->currentIndex() != target) {
                combo->setCurrentIndex(target);
            }
        }
        const bool customMode = selectedKind_ != SelectionKind::None
                                && draft_.modes[index] == SkinImageMode::Custom;
        if (roleMode_[index]) {
            roleMode_[index]->setEnabled(editable);
        }
        if (rolePngBtn_[index]) {
            rolePngBtn_[index]->setEnabled(editable && customMode);
            rolePngBtn_[index]->setToolTip(customMode
                                               ? tr("选择图片（PNG/JPG/JPEG/WebP/BMP/GIF/TIFF；非 PNG 经系统 ffmpeg 转换，结果 ≤2 MiB、≤4096×4096）")
                                               : tr("仅“自定义 PNG”模式可选择图片"));
        }
        if (roleResetBtn_[index]) {
            roleResetBtn_[index]->setEnabled(editable && roleDirty(i));
            roleResetBtn_[index]->setToolTip(tr("恢复该图片组读取时的模式、配方与图片选择（不写入磁盘）"));
        }
        if (roleState_[index]) {
            const QString state = selectedKind_ == SelectionKind::None ? QStringLiteral("—") : roleImageState(i);
            roleState_[index]->setText(state);
            const bool missingPng = selectedKind_ != SelectionKind::None
                                    && draft_.modes[index] == SkinImageMode::Custom
                                    && draft_.customImages[index].data.isEmpty()
                                    && draft_.theme.value(skinRoleImageKey(static_cast<SkinImageRole>(i))).isEmpty();
            roleState_[index]->setForegroundRole(missingPng ? DPalette::TextWarning : DPalette::TextTips);
            const SkinImageRole role = static_cast<SkinImageRole>(i);
            roleState_[index]->setToolTip(tr("配置节：%1\n文件：%2")
                                              .arg(skinRoleGroupPath(role), skinRoleFileName(role)));
        }
    }
    if (saveApplyCheck_) {
        saveApplyCheck_->setEnabled(editable);
    }
    if (saveApplyLabel_) {
        saveApplyLabel_->setEnabled(editable);
    }
    dirty_ = draftDirty();
}

void SkinPage::updateActionStates()
{
    dirty_ = draftDirty();
    const bool hasSelection = selectedKind_ != SelectionKind::None;
    const bool canWrite = !offline_ && library_.writable;
    const SkinThemeEntry *entry = selectedEntry();
    bool usable = false;
    if (selectedKind_ == SelectionKind::Preset) {
        usable = selectionError_.isEmpty();
    } else if (entry) {
        usable = entry->complete && selectionError_.isEmpty();
    }
    const bool managed = entry && entry->managed;
    const bool supportsDarkPair = framework_ == FcitxFramework::Fcitx4 ? false : true;
    auto applyTip = [](QAbstractButton *button, bool enabled, const QString &disabledReason, const QString &tip) {
        if (!button) {
            return;
        }
        button->setEnabled(enabled);
        button->setToolTip(enabled ? tip : disabledReason);
    };

    const QString offlineReason = tr("离线模式下写入已禁用。");
    const QString blockedReason = !library_.blockers.isEmpty()
                                      ? tr("当前环境禁止写入：%1").arg(library_.blockers.join(QStringLiteral("；")))
                                      : tr("当前环境禁止写入。");
    const QString writeReason = offline_ ? offlineReason : blockedReason;

    if (applyBtn_) {
        applyBtn_->setText(tr("应用"));
        const bool enabled = hasSelection && canWrite && usable;
        QString reason = writeReason;
        if (!hasSelection) {
            reason = tr("请先选择主题。");
        } else if (!usable) {
            reason = tr("所选主题不可用，无法应用。");
        }
        applyTip(applyBtn_, enabled, reason,
                 supportsDarkPair && pairCheck_ && pairCheck_->isChecked()
                     ? tr("按浅色/深色配对应用并跟随系统深浅色")
                     : (supportsDarkPair ? tr("将所选主题设为当前浅色主题") : tr("将所选主题设为当前皮肤")));
    }
    if (pairCheck_) {
        if (!supportsDarkPair && pairCheck_->isChecked()) {
            const QSignalBlocker blocker(pairCheck_);
            pairCheck_->setChecked(false);
        }
        pairCheck_->setEnabled(hasSelection && canWrite && supportsDarkPair);
        pairCheck_->setToolTip(supportsDarkPair
                                   ? tr("按浅色/深色主题配对应用，并跟随系统深浅色切换")
                                   : tr("当前 fcitx4 基线仅支持单皮肤，不支持跟随系统深浅色"));
    }
    if (pairLabel_) {
        pairLabel_->setEnabled(hasSelection && canWrite && supportsDarkPair);
        pairLabel_->setToolTip(supportsDarkPair
                                   ? tr("按浅色/深色主题配对应用，并跟随系统深浅色切换")
                                   : tr("当前 fcitx4 基线仅支持单皮肤，不支持跟随系统深浅色"));
    }
    if (copyBtn_) {
        const bool enabled = hasSelection && canWrite && usable;
        applyTip(copyBtn_, enabled, !hasSelection ? tr("请先选择主题。") : (usable ? writeReason : tr("所选主题不可用，无法复制。")),
                 tr("复制为可编辑的受管主题"));
    }
    if (importBtn_) {
        applyTip(importBtn_, canWrite, writeReason, tr("导入 .t9skin 主题包"));
    }
    if (exportBtn_) {
        const bool enabled = hasSelection && !offline_ && usable;
        QString reason = offlineReason;
        if (!hasSelection) {
            reason = tr("请先选择主题。");
        } else if (!usable) {
            reason = tr("所选主题不可用，无法导出。");
        }
        applyTip(exportBtn_, enabled, reason, tr("导出为 .t9skin 主题包"));
    }
    if (resetBtn_) {
        const bool enabled = managed && canWrite && hasSelection;
        QString reason = writeReason;
        if (!hasSelection) {
            reason = tr("请先选择主题。");
        } else if (!managed) {
            reason = tr("仅受管主题可重置基线。");
        }
        applyTip(resetBtn_, enabled, reason, tr("恢复受管主题到基线（会二次确认）"));
    }
    if (deleteBtn_) {
        const bool enabled = managed && canWrite && hasSelection;
        QString reason = writeReason;
        if (!hasSelection) {
            reason = tr("请先选择主题。");
        } else if (!managed) {
            reason = tr("仅受管主题可删除；外部/系统主题只读。");
        }
        applyTip(deleteBtn_, enabled, reason, tr("删除受管主题（会二次确认）"));
    }
    if (saveBtn_) {
        const bool enabled = canEditNow() && dirty_ && invalidColorKeys_.isEmpty();
        QString reason;
        if (offline_) {
            reason = offlineReason;
        } else if (!library_.writable) {
            reason = blockedReason;
        } else if (!invalidColorKeys_.isEmpty()) {
            reason = tr("颜色输入无效，请先修正或重置。");
        } else if (!editing_) {
            reason = tr("仅受管主题可编辑。");
        } else {
            reason = tr("没有未保存的修改。");
        }
        applyTip(saveBtn_, enabled, reason, tr("保存图片组与颜色修改"));
    }
    updateColorState();
}

// ---------------------------------------------------------------------------
// 离线预览
// ---------------------------------------------------------------------------

void SkinPage::updatePreview()
{
    auto setPreviewNote = [this](const QString &text) {
        if (!previewNote_) return;
        previewNote_->setText(text);
        previewNote_->setVisible(!text.isEmpty());
    };
    if (selectedKind_ == SelectionKind::None) {
        previewImage_ = QImage();
        previewError_.clear();
        if (previewLabel_) {
            previewLabel_->setPixmap(QPixmap());
            previewLabel_->setText(tr("选择主题查看预览"));
        }
        setPreviewNote(QString());
        return;
    }
    if (!selectionError_.isEmpty()) {
        previewImage_ = QImage();
        previewError_ = selectionError_;
        if (previewLabel_) {
            previewLabel_->setPixmap(QPixmap());
            previewLabel_->setText(tr("无法预览"));
        }
        setPreviewNote(tr("预览提示：%1").arg(selectionError_));
        return;
    }
    QString error;
    const QImage image = renderPreviewImage(draft_, themeDir_, &error);
    previewImage_ = image;
    previewError_ = error;
    if (previewLabel_) {
        if (image.isNull()) {
            previewLabel_->setPixmap(QPixmap());
            previewLabel_->setText(tr("无法生成预览"));
        } else {
            previewLabel_->setText(QString());
            previewLabel_->setPixmap(QPixmap::fromImage(image).scaled(
                previewLabel_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }
    }
    setPreviewNote(error.isEmpty() ? QString() : tr("预览提示：%1").arg(error));
}

// ---------------------------------------------------------------------------
// 颜色编辑（fcitx5 classicui 主题颜色项）
// ---------------------------------------------------------------------------

QString SkinPage::colorDisplayName(int index) const
{
    switch (index) {
    case 0:
        return tr("候选文字");
    case 1:
        return tr("预编辑高亮");
    case 2:
        return tr("预编辑底色");
    case 3:
        return tr("高亮候选");
    case 4:
        return tr("面板底色");
    case 5:
        return tr("高亮底色");
    case 6:
        return tr("菜单文字");
    case 7:
        return tr("菜单高亮");
    case 8:
        return tr("菜单底色");
    case 9:
        return tr("菜单高亮底");
    default:
        return QString();
    }
}

bool SkinPage::colorDirty(int index) const
{
    const QList<ColorSpec> &specs = colorSpecs();
    if (index < 0 || index >= specs.size()) {
        return false;
    }
    const ColorSpec &spec = specs.at(index);
    const QString key = QString::fromLatin1(spec.key);
    if (draft_.theme.value(key) != loadedDraft_.theme.value(key)) {
        return true;
    }
    if (spec.syncRole != kRoleNone) {
        const auto roleIndex = static_cast<size_t>(spec.syncRole);
        return draft_.recipes.roles[roleIndex].fill != loadedDraft_.recipes.roles[roleIndex].fill;
    }
    return false;
}

void SkinPage::setColorEditText(int index, const QString &text)
{
    if (index < 0 || index >= colorEdits_.size()) {
        return;
    }
    auto *edit = colorEdits_.at(index);
    if (!edit) {
        return;
    }
    const QSignalBlocker blocker(edit);
    edit->setText(text);
}

bool SkinPage::applyColorValue(int index, const QString &text, bool updateText)
{
    const QList<ColorSpec> &specs = colorSpecs();
    if (index < 0 || index >= specs.size()) {
        return false;
    }
    const ColorSpec &spec = specs.at(index);
    const QString key = QString::fromLatin1(spec.key);
    bool ok = false;
    const QString normalized = SkinTheme::normalizeColor(text.trimmed(), &ok);
    if (!ok) {
        if (!invalidColorKeys_.contains(key)) {
            invalidColorKeys_.append(key);
        }
        return false;
    }
    if (!canEditNow()) {
        return false;
    }
    invalidColorKeys_.removeAll(key);
    draft_.theme.setValue(key, normalized);
    if (spec.syncRole != kRoleNone) {
        const auto roleIndex = static_cast<size_t>(spec.syncRole);
        // 始终同步配方 fill：生成/自定义模式下保存与预览使用 fill；原生模式保存时也由主题键回填，
        // 这样之后切换到生成/自定义模式不会丢失本次颜色修改。
        draft_.recipes.roles[roleIndex].fill = normalized;
    }
    if (updateText) {
        setColorEditText(index, normalized);
    }
    return true;
}

void SkinPage::onColorTextChanged(int index, const QString &text)
{
    const QList<ColorSpec> &specs = colorSpecs();
    if (index < 0 || index >= specs.size() || !canEditNow()) {
        updateColorState();
        return;
    }
    const bool valid = applyColorValue(index, text, false);
    updateColorState();
    updateRoleEditors();
    updateActionStates();
    if (valid) {
        updatePreview();
    }
}

void SkinPage::chooseColor(int index)
{
    const QList<ColorSpec> &specs = colorSpecs();
    if (index < 0 || index >= specs.size() || !canEditNow()) {
        return;
    }
    const QString key = QString::fromLatin1(specs.at(index).key);
    QColor initial = SkinTheme::toColor(draft_.theme.value(key));
    if (!initial.isValid()) {
        initial = SkinTheme::toColor(loadedDraft_.theme.value(key));
    }
    if (!initial.isValid()) {
        initial = QColor(Qt::black);
    }
    Dtk::Widget::DColorDialog dialog(initial, this);
    dialog.setWindowTitle(tr("选择颜色 - %1").arg(colorDisplayName(index)));
    dialog.setOption(QColorDialog::ShowAlphaChannel, true);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QColor color = dialog.selectedColor();
    if (!color.isValid()) {
        return;
    }
    if (!applyColorValue(index, SkinTheme::formatColor(color), true)) {
        updateColorState();
        return;
    }
    const QString message = tr("已修改颜色“%1”（尚未保存）。").arg(colorDisplayName(index));
    showResult(message, true);
    emitMessage(message, true);
    updateRoleEditors();
    updateColorState();
    updateActionStates();
    updatePreview();
}

void SkinPage::resetColor(int index)
{
    const QList<ColorSpec> &specs = colorSpecs();
    if (index < 0 || index >= specs.size() || !canEditNow()) {
        return;
    }
    const ColorSpec &spec = specs.at(index);
    const QString key = QString::fromLatin1(spec.key);
    const QString baseline = loadedDraft_.theme.value(key);
    draft_.theme.setValue(key, baseline);
    if (spec.syncRole != kRoleNone) {
        const auto roleIndex = static_cast<size_t>(spec.syncRole);
        draft_.recipes.roles[roleIndex].fill = loadedDraft_.recipes.roles[roleIndex].fill;
    }
    invalidColorKeys_.removeAll(key);
    setColorEditText(index, baseline);
    const QString text = tr("已重置颜色“%1”为读取时的值（尚未保存）。").arg(colorDisplayName(index));
    showResult(text, true);
    emitMessage(text, true);
    updateRoleEditors();
    updateColorState();
    updateActionStates();
    updatePreview();
}

void SkinPage::resetAllColors()
{
    if (!canEditNow()) {
        return;
    }
    const QList<ColorSpec> &specs = colorSpecs();
    for (int i = 0; i < specs.size(); ++i) {
        const ColorSpec &spec = specs.at(i);
        const QString key = QString::fromLatin1(spec.key);
        const QString baseline = loadedDraft_.theme.value(key);
        draft_.theme.setValue(key, baseline);
        if (spec.syncRole != kRoleNone) {
            const auto roleIndex = static_cast<size_t>(spec.syncRole);
            draft_.recipes.roles[roleIndex].fill = loadedDraft_.recipes.roles[roleIndex].fill;
        }
        setColorEditText(i, baseline);
    }
    invalidColorKeys_.clear();
    const QString text = tr("已重置全部颜色为读取时的值（尚未保存）。");
    showResult(text, true);
    emitMessage(text, true);
    updateRoleEditors();
    updateColorState();
    updateActionStates();
    updatePreview();
}

void SkinPage::updateColorEditors()
{
    const QList<ColorSpec> &specs = colorSpecs();
    invalidColorKeys_.clear();
    for (int i = 0; i < specs.size(); ++i) {
        const QString value = draft_.theme.value(QString::fromLatin1(specs.at(i).key));
        if (auto *edit = colorEdits_.value(i)) {
            const QSignalBlocker blocker(edit);
            edit->setText(value);
            edit->setAlert(false);
        }
    }
    updateColorState();
}

void SkinPage::updateColorState()
{
    const QList<ColorSpec> &specs = colorSpecs();
    const bool editable = canEditNow();
    bool anyDirty = false;
    QStringList invalidLabels;
    for (int i = 0; i < specs.size(); ++i) {
        const ColorSpec &spec = specs.at(i);
        const QString key = QString::fromLatin1(spec.key);
        const bool dirty = colorDirty(i);
        anyDirty = anyDirty || dirty;
        if (auto *edit = colorEdits_.value(i)) {
            edit->setEnabled(editable);
            const bool invalid = invalidColorKeys_.contains(key);
            edit->setAlert(invalid);
            if (invalid && !invalidLabels.contains(colorDisplayName(i))) {
                invalidLabels.append(colorDisplayName(i));
            }
        }
        if (auto *swatch = colorSwatchBtns_.value(i)) {
            swatch->setEnabled(editable);
            QColor color = SkinTheme::toColor(draft_.theme.value(key));
            if (!color.isValid()) {
                color = SkinTheme::toColor(loadedDraft_.theme.value(key));
            }
            if (!color.isValid()) {
                color = QColor(0x30, 0x30, 0x30, 255);
            }
            swatch->setIcon(makeColorSwatchIcon(color));
        }
        if (auto *resetBtn = colorResetBtns_.value(i)) {
            resetBtn->setEnabled(editable && dirty);
            resetBtn->setToolTip(dirty ? tr("恢复为读取主题时的值（尚未保存）")
                                       : tr("当前颜色与读取主题时一致"));
        }
    }
    if (colorResetAllBtn_) {
        colorResetAllBtn_->setEnabled(editable && (anyDirty || !invalidColorKeys_.isEmpty()));
    }
    if (colorError_) {
        if (invalidColorKeys_.isEmpty()) {
            colorError_->clear();
            colorError_->setVisible(false);
        } else {
            colorError_->setText(
                tr("颜色格式无效：%1（示例 #RRGGBB 或 #RRGGBBAA）").arg(invalidLabels.join(tr("、"))));
            colorError_->setVisible(true);
        }
    }
}

QImage SkinPage::renderPreviewImage(const SkinDraft &draft, const QString &themeDir, QString *error) const
{
    if (error) {
        error->clear();
    }
    QImage canvas(kPreviewWidth, kPreviewHeight, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // 中性渐变背景：便于观察浅色/深色半透明面板与投影。
    QLinearGradient backdrop(0, 0, 0, kPreviewHeight);
    backdrop.setColorAt(0.0, QColor(0x6f, 0x7a, 0x88));
    backdrop.setColorAt(1.0, QColor(0x3d, 0x45, 0x50));
    painter.fillRect(canvas.rect(), backdrop);

    // 生成预览用内存副本：把八组图片的可见字段投影到主题（与 core 物化语义一致，不写盘）。
    SkinDraft effective = draft;
    std::array<QImage, kSkinImageRoleCount> images;
    QStringList errors;
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        const auto index = static_cast<size_t>(i);
        const SkinImageMode mode = effective.modes[index];
        const SkinRoleRecipe recipe = effective.recipes.roles[index];
        if (mode == SkinImageMode::Native) {
            effective.theme.setValue(skinRoleImageKey(role), QString());
            continue;
        }
        const QString imageName = mode == SkinImageMode::Generated
                                      ? skinRoleFileName(role)
                                      : QStringLiteral("custom-%1-000000000000.png").arg(skinRoleId(role));
        projectRoleVisuals(effective.theme, role, recipe, mode, imageName);
        QString roleError;
        const QImage image = skinPreviewRoleImage(draft, role, themeDir, &roleError);
        if (image.isNull()) {
            if (!roleError.isEmpty()) {
                errors.append(tr("%1：%2").arg(roleDisplayName(i), roleError));
            }
            continue;
        }
        images[index] = image;
    }

    const SkinTheme &theme = effective.theme;

    // ----- 输入面板 -----
    const QRectF panelRect(20, 18, 520, 146);
    drawRole(painter, panelRect, SkinImageRole::Panel, theme, images);
    const SkinBox contentMargin = boxOf(theme, QStringLiteral("InputPanel/ContentMargin/"));
    const int cl = qMax(8, contentMargin.left);
    const int cr = qMax(8, contentMargin.right);
    const int ct = qMax(8, contentMargin.top);
    const int cb = qMax(8, contentMargin.bottom);
    const QRectF content = panelRect.adjusted(cl, ct, -cr, -cb);
    const QColor normalText = colorOf(theme, QStringLiteral("InputPanel/NormalColor"), QColor(0, 0, 0, 255));
    const QColor highlightText = colorOf(theme, QStringLiteral("InputPanel/HighlightCandidateColor"), QColor(255, 255, 255, 255));
    const QColor preeditHighlightText = colorOf(theme, QStringLiteral("InputPanel/HighlightColor"), QColor(255, 255, 255, 255));
    const QColor preeditHighlightBg = colorOf(theme, QStringLiteral("InputPanel/HighlightBackgroundColor"),
                                              QColor(0xa5, 0xa5, 0xa5, 255));

    QFont textFont = painter.font();
    textFont.setPixelSize(14);
    painter.setFont(textFont);
    const QFontMetricsF textMetrics(painter.font());
    // 预览内容为示例文本（非界面文案）：预编辑串“ni ”使用普通文字色，“hao”使用高亮文字/底色。
    const QString preeditNormal = QStringLiteral("ni ");
    const QString preeditHighlight = QStringLiteral("hao");
    const qreal preeditBaseline = content.top() + 16;
    painter.setPen(normalText);
    painter.drawText(QPointF(content.left(), preeditBaseline), preeditNormal);
    const qreal preeditHighlightX = content.left() + textMetrics.horizontalAdvance(preeditNormal);
    const qreal preeditHighlightWidth = textMetrics.horizontalAdvance(preeditHighlight);
    if (preeditHighlightBg.alpha() > 0) {
        const QRectF preeditBg(preeditHighlightX - 1, preeditBaseline - textMetrics.ascent() - 1,
                               preeditHighlightWidth + 2, textMetrics.height() + 2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(preeditHighlightBg);
        painter.drawRoundedRect(preeditBg, 2, 2);
        painter.setBrush(Qt::NoBrush);
    }
    painter.setPen(preeditHighlightText);
    painter.drawText(QPointF(preeditHighlightX, preeditBaseline), preeditHighlight);

    const QStringList candidates = {QStringLiteral("1 你好"), QStringLiteral("2 拟好"), QStringLiteral("3 你"),
                                    QStringLiteral("4 尼")};
    const qreal rowTop = content.top() + 26;
    const qreal rowHeight = 32;
    const bool fullWidth = theme.value(QStringLiteral("InputPanel/FullWidthHighlight"))
                               .compare(QLatin1String("False"), Qt::CaseInsensitive)
                           != 0;
    qreal rowWidth = content.width();
    if (!fullWidth) {
        rowWidth = qMin(rowWidth, textMetrics.horizontalAdvance(candidates.at(0)) + 28.0);
    }
    const QRectF highlightRect(content.left(), rowTop, rowWidth, rowHeight);
    drawRole(painter, highlightRect, SkinImageRole::Highlight, theme, images);
    qreal textX = highlightRect.left() + 12;
    const qreal textBaseline = highlightRect.center().y() + (textMetrics.ascent() - textMetrics.descent()) / 2.0;
    for (int i = 0; i < candidates.size(); ++i) {
        const QString &candidate = candidates.at(i);
        const qreal advance = textMetrics.horizontalAdvance(candidate);
        if (i > 0 && textX + advance > highlightRect.right() - 6) {
            break;
        }
        painter.setPen(i == 0 ? highlightText : normalText);
        painter.drawText(QPointF(textX, textBaseline), candidate);
        textX += advance + 18;
    }

    const qreal arrowSize = 18;
    const QRectF prevRect(content.right() - 2 * arrowSize - 6, content.bottom() - arrowSize, arrowSize, arrowSize);
    const QRectF nextRect(prevRect.right() + 4, prevRect.top(), arrowSize, arrowSize);
    drawRole(painter, prevRect, SkinImageRole::PrevPage, theme, images);
    drawRole(painter, nextRect, SkinImageRole::NextPage, theme, images);

    // ----- 菜单 -----
    const QRectF menuRect(304, 190, 236, 132);
    drawRole(painter, menuRect, SkinImageRole::MenuBackground, theme, images);
    const SkinBox menuMargin = boxOf(theme, QStringLiteral("Menu/ContentMargin/"));
    const int ml = qMax(8, menuMargin.left);
    const int mr = qMax(8, menuMargin.right);
    const int mt = qMax(6, menuMargin.top);
    const int mb = qMax(6, menuMargin.bottom);
    const QRectF menuContent = menuRect.adjusted(ml, mt, -mr, -mb);
    const QColor menuText = colorOf(theme, QStringLiteral("Menu/NormalColor"), QColor(0, 0, 0, 255));
    const QColor menuHighlightText = colorOf(theme, QStringLiteral("Menu/HighlightCandidateColor"), QColor(255, 255, 255, 255));
    const QColor separatorColor = colorOf(theme, QStringLiteral("Menu/Separator/Color"), QColor(0, 0, 0, 0));
    const QStringList menuEntries = {QStringLiteral("1 你好"), QStringLiteral("2 拟好"), QStringLiteral("3 你"),
                                     QStringLiteral("4 尼")};
    const qreal itemHeight = qBound<qreal>(20.0, (menuContent.height() - 4) / 4.0, 30.0);
    QFont menuFont = painter.font();
    menuFont.setPixelSize(13);
    for (int i = 0; i < menuEntries.size(); ++i) {
        const QRectF row(menuContent.left(), menuContent.top() + i * itemHeight, menuContent.width(), itemHeight);
        if (i == 1) {
            drawRole(painter, row, SkinImageRole::MenuHighlight, theme, images);
        }
        if (i == 2 && separatorColor.alpha() > 0) {
            painter.setPen(QPen(separatorColor, 1));
            painter.drawLine(QPointF(row.left(), row.top()), QPointF(row.right(), row.top()));
        }
        painter.setFont(menuFont);
        painter.setPen(i == 1 ? menuHighlightText : menuText);
        const QFontMetricsF menuMetrics(menuFont);
        qreal itemX = row.left() + 6;
        if (i == 2) {
            const QRectF checkRect(row.left() + 4, row.center().y() - 8, 16, 16);
            drawRole(painter, checkRect, SkinImageRole::CheckBox, theme, images);
            itemX = checkRect.right() + 6;
        }
        qreal itemRight = row.right() - 4;
        if (i == 3) {
            const QRectF subRect(row.right() - 16, row.center().y() - 6, 12, 12);
            drawRole(painter, subRect, SkinImageRole::SubMenu, theme, images);
            itemRight = subRect.left() - 4;
        }
        const qreal baseline = row.center().y() + (menuMetrics.ascent() - menuMetrics.descent()) / 2.0;
        const QString label = menuMetrics.elidedText(menuEntries.at(i), Qt::ElideRight, qMax<qreal>(10.0, itemRight - itemX));
        painter.drawText(QPointF(itemX, baseline), label);
    }

    // ----- 颜色样本 -----
    struct Swatch {
        QString key;
        QString label;
    };
    const QVector<Swatch> swatches = {
        {QStringLiteral("InputPanel/NormalColor"), tr("候选文字")},
        {QStringLiteral("InputPanel/HighlightColor"), tr("预编辑高亮字")},
        {QStringLiteral("InputPanel/HighlightBackgroundColor"), tr("预编辑高亮底")},
        {QStringLiteral("InputPanel/HighlightCandidateColor"), tr("高亮文字")},
        {QStringLiteral("InputPanel/Background/Color"), tr("面板底色")},
        {QStringLiteral("InputPanel/Highlight/Color"), tr("高亮底色")},
        {QStringLiteral("Menu/NormalColor"), tr("菜单文字")},
        {QStringLiteral("Menu/HighlightCandidateColor"), tr("菜单高亮字")},
        {QStringLiteral("Menu/Background/Color"), tr("菜单底色")},
        {QStringLiteral("Menu/Highlight/Color"), tr("菜单高亮底")},
    };
    QFont legendFont = painter.font();
    legendFont.setPixelSize(9);
    painter.setFont(legendFont);
    painter.setPen(QColor(0xe8, 0xec, 0xf2));
    painter.drawText(QPointF(20, 182), tr("颜色"));
    for (int i = 0; i < swatches.size(); ++i) {
        const int col = i % 2;
        const int row = i / 2;
        const qreal x = 20 + col * 140;
        const qreal y = 190 + row * 24;
        const QColor color = colorOf(theme, swatches.at(i).key, QColor(0x30, 0x30, 0x30, 255));
        painter.setPen(QPen(QColor(255, 255, 255, 90), 1));
        painter.setBrush(color.alpha() == 0 ? QColor(0x30, 0x30, 0x30, 255) : color);
        painter.drawRoundedRect(QRectF(x, y, 16, 16), 4, 4);
        painter.setPen(QColor(0xe8, 0xec, 0xf2));
        painter.setBrush(Qt::NoBrush);
        const QString hex = theme.value(swatches.at(i).key);
        painter.drawText(QPointF(x + 22, y + 12), tr("%1 %2").arg(swatches.at(i).label, hex));
    }

    painter.end();
    if (error) {
        *error = errors.join(tr("；"));
    }
    return canvas;
}

// ---------------------------------------------------------------------------
// 结果与消息
// ---------------------------------------------------------------------------

void SkinPage::showResult(const QString &text, bool ok)
{
    if (!resultLabel_) {
        return;
    }
    resultLabel_->setForegroundRole(ok ? DPalette::TextTitle : DPalette::TextWarning);
    resultLabel_->setText(text);
    resultLabel_->setVisible(!text.isEmpty());
}

void SkinPage::emitMessage(const QString &text, bool ok)
{
    if (onMessage) {
        onMessage(text, ok);
    }
}

QString SkinPage::formatResult(const QString &title, const SkinOperationResult &result) const
{
    QString text;
    if (result.ok) {
        text = result.error.isEmpty() ? tr("[成功] %1").arg(title) : tr("[成功] %1：%2").arg(title, result.error);
    } else {
        text = result.error.isEmpty() ? tr("[失败] %1").arg(title) : tr("[失败] %1：%2").arg(title, result.error);
    }
    for (const QString &warning : result.warnings) {
        if (!warning.isEmpty()) {
            text += tr("\n提示：%1").arg(warning);
        }
    }
    if (result.ok && !result.packagePath.isEmpty()) {
        text += tr("\n导出目录：%1").arg(result.packagePath);
    }
    return text;
}

// ---------------------------------------------------------------------------
// 确认与路径选择
// ---------------------------------------------------------------------------

bool SkinPage::confirmDanger(const QString &title, const QString &message, const QString &confirmText)
{
    if (confirmHandler_) {
        return confirmHandler_(title, message, confirmText);
    }
    DDialog dialog(title, message, this);
    dialog.setWordWrapMessage(true);
    dialog.setIcon(QIcon::fromTheme(QStringLiteral("dialog-warning"),
                                    style()->standardIcon(QStyle::SP_MessageBoxWarning)));
    // 默认按钮为“取消”，避免回车直接执行危险动作。
    dialog.addButton(tr("取消"), true, DDialog::ButtonNormal);
    dialog.addButton(confirmText, false, DDialog::ButtonWarning);
    return dialog.exec() == 1;
}

bool SkinPage::confirmExternalConflict(const QString &title, const QString &error)
{
    const QString message = tr("“%1”检测到外部修改：\n%2\n\n继续操作会覆盖这些外部修改；取消则不会写入任何内容。")
                                .arg(title, error);
    return confirmDanger(tr("检测到外部修改"), message, tr("覆盖并继续"));
}

QString SkinPage::choosePath(bool directory, const QString &title, const QString &startDir, const QString &nameFilter)
{
    if (pathChooser_) {
        return pathChooser_(directory, title, startDir, nameFilter);
    }
    QString start = startDir;
    if (start.isEmpty() || !QDir(start).exists()) {
        start = paths_.home();
    }
    // 使用 DTK 原生文件对话框（保持各平台/主题一致外观），仅用于选择，不直接写盘。
    Dtk::Widget::DFileDialog dialog(this);
    dialog.setWindowTitle(title);
    dialog.setDirectory(start);
    if (directory) {
        dialog.setFileMode(QFileDialog::Directory);
        dialog.setOption(QFileDialog::ShowDirsOnly, true);
        dialog.setOption(QFileDialog::DontResolveSymlinks, true);
    } else {
        dialog.setFileMode(QFileDialog::ExistingFile);
        dialog.setAcceptMode(QFileDialog::AcceptOpen);
        if (!nameFilter.isEmpty()) {
            dialog.setNameFilter(nameFilter);
        }
    }
    if (dialog.exec() != QDialog::Accepted) {
        return QString();
    }
    const QStringList selected = dialog.selectedFiles();
    return selected.isEmpty() ? QString() : selected.first();
}

// ---------------------------------------------------------------------------
// 写操作
// ---------------------------------------------------------------------------

SkinOperationResult SkinPage::executeOperation(const QString &title,
                                               const std::function<SkinOperationResult(bool)> &operation,
                                               const QString &extraWarning)
{
    SkinOperationResult result = operation(false);
    if (!result.ok && result.conflict) {
        if (!confirmExternalConflict(title, result.error)) {
            const QString canceled = tr("已取消：检测到外部修改，未写入任何内容。");
            showResult(canceled, true);
            emitMessage(canceled, true);
            return result;
        }
        result = operation(true);
    }
    QString text = formatResult(title, result);
    if (result.ok && !extraWarning.isEmpty()) {
        text += tr("\n提示：%1").arg(extraWarning);
    }
    showResult(text, result.ok);
    emitMessage(text, result.ok);
    if (result.ok) {
        refresh();
        if (onEnvironmentChanged) {
            onEnvironmentChanged();
        }
    }
    return result;
}

void SkinPage::applySelected()
{
    if (selectedKind_ == SelectionKind::None || offline_ || !library_.writable) {
        return;
    }
    const bool paired = pairCheck_ && pairCheck_->isChecked() && framework_ != FcitxFramework::Fcitx4;
    if (selectedKind_ == SelectionKind::Preset) {
        SkinPresetInfo info;
        if (!skinFindPreset(selectedId_, &info)) {
            return;
        }
        const SkinPresetApplyMode mode = paired ? SkinPresetApplyMode::Paired
                                                : (info.dark ? SkinPresetApplyMode::DarkOnly
                                                             : SkinPresetApplyMode::LightOnly);
        const QString source = paired ? info.family : selectedId_;
        const QString title = paired ? tr("%1（浅深配对）").arg(info.familyNameZh.isEmpty() ? info.nameZh : info.familyNameZh)
                                     : tr("%1").arg(!info.nameZh.isEmpty() ? info.nameZh : info.nameEn);
        executeOperation(tr("应用预设“%1”").arg(title),
                         [this, source, mode](bool force) { return store_->applyPreset(source, mode, force); });
        return;
    }
    const SkinThemeEntry *entry = selectedEntry();
    if (!entry || !entry->complete || !selectionError_.isEmpty()) {
        return;
    }
    if (paired) {
        const SkinThemeEntry *counterpart = nullptr;
        if (!entry->family.isEmpty()) {
            for (const SkinThemeEntry &candidate : library_.themes) {
                if (candidate.id != entry->id && candidate.family == entry->family && candidate.dark != entry->dark
                    && candidate.complete) {
                    counterpart = &candidate;
                    break;
                }
            }
        }
        if (counterpart) {
            const QString lightId = entry->dark ? counterpart->id : entry->id;
            const QString darkId = entry->dark ? entry->id : counterpart->id;
            executeOperation(tr("应用主题配对“%1”").arg(selectionDisplayName()),
                             [this, lightId, darkId](bool force) {
                                 return store_->applyThemePair(lightId, darkId, force);
                             });
            return;
        }
        executeOperation(tr("应用主题“%1”").arg(selectionDisplayName()),
                         [this, id = entry->id](bool force) { return store_->applyTheme(id, force); },
                         tr("未找到同族的另一明暗主题，已按单个主题固定绑定。"));
        return;
    }
    executeOperation(tr("应用主题“%1”").arg(selectionDisplayName()),
                     [this, id = entry->id](bool force) { return store_->applyTheme(id, force); });
}

void SkinPage::copySelected()
{
    if (selectedKind_ == SelectionKind::None || offline_ || !library_.writable || !selectionError_.isEmpty()) {
        return;
    }
    if (selectedKind_ == SelectionKind::Theme) {
        const SkinThemeEntry *entry = selectedEntry();
        if (!entry || !entry->complete) {
            return;
        }
    }
    const QString sourceId = selectedId_;
    const QString sourceName = selectionDisplayName();
    const SkinOperationResult result = executeOperation(
        tr("创建副本“%1”").arg(sourceName),
        [this, sourceId](bool force) { return store_->copyTheme(sourceId, QString(), false, force); });
    if (result.ok && !result.themeId.isEmpty()) {
        selectById(SelectionKind::Theme, result.themeId);
    }
}

void SkinPage::deleteSelected()
{
    const SkinThemeEntry *entry = selectedEntry();
    if (!entry || !entry->managed || offline_ || !library_.writable) {
        return;
    }
    const QString id = entry->id;
    const QString name = selectionDisplayName();
    const QString message = tr("确定删除受管主题“%1”吗？\n主题目录将被移除；若正被 classicui 使用，会改绑同族预设或默认主题。"
                               "删除会记录事务，可在回滚中恢复。")
                                .arg(name);
    if (!confirmDanger(tr("删除受管主题"), message, tr("删除"))) {
        const QString canceled = tr("已取消删除，未写入任何内容。");
        showResult(canceled, true);
        emitMessage(canceled, true);
        return;
    }
    executeOperation(tr("删除主题“%1”").arg(name), [this, id](bool force) { return store_->deleteTheme(id, force); });
}

void SkinPage::resetSelected()
{
    const SkinThemeEntry *entry = selectedEntry();
    if (!entry || !entry->managed || offline_ || !library_.writable) {
        return;
    }
    const QString id = entry->id;
    const QString name = selectionDisplayName();
    const QString message = tr("将用基线快照覆盖受管主题“%1”当前的 theme.conf 与图片资源，未保存的编辑不会保留。是否继续？").arg(name);
    if (!confirmDanger(tr("重置到基线"), message, tr("重置基线"))) {
        const QString canceled = tr("已取消重置，未写入任何内容。");
        showResult(canceled, true);
        emitMessage(canceled, true);
        return;
    }
    executeOperation(tr("重置基线“%1”").arg(name), [this, id](bool force) { return store_->resetTheme(id, force); });
}

void SkinPage::importTheme()
{
    if (offline_ || !library_.writable) {
        return;
    }
    const QString source = choosePath(true, tr("选择 .t9skin 目录或旧式主题目录"), paths_.home(), QString());
    if (source.isEmpty()) {
        const QString canceled = tr("已取消导入。");
        showResult(canceled, true);
        emitMessage(canceled, true);
        return;
    }
    const SkinOperationResult result = executeOperation(
        tr("导入主题"), [this, source](bool force) { return store_->importTheme(source, QString(), false, force); });
    if (result.ok && !result.themeId.isEmpty()) {
        selectById(SelectionKind::Theme, result.themeId);
    }
}

void SkinPage::exportSelected()
{
    if (selectedKind_ == SelectionKind::None || offline_ || !selectionError_.isEmpty()) {
        return;
    }
    if (selectedKind_ == SelectionKind::Theme) {
        const SkinThemeEntry *entry = selectedEntry();
        if (!entry || !entry->complete) {
            return;
        }
    }
    const QString id = selectedId_;
    const QString name = selectionDisplayName();
    const QString destination = choosePath(true, tr("选择导出目录"), paths_.home(), QString());
    if (destination.isEmpty()) {
        const QString canceled = tr("已取消导出。");
        showResult(canceled, true);
        emitMessage(canceled, true);
        return;
    }
    const SkinOperationResult result = store_->exportTheme(id, destination);
    const QString text = formatResult(tr("导出主题“%1”").arg(name), result);
    showResult(text, result.ok);
    emitMessage(text, result.ok);
}

void SkinPage::saveEdited()
{
    if (!canEditNow() || !dirty_) {
        return;
    }
    if (!invalidColorKeys_.isEmpty()) {
        QStringList invalidLabels;
        const QList<ColorSpec> &specs = colorSpecs();
        for (int i = 0; i < specs.size(); ++i) {
            if (invalidColorKeys_.contains(QString::fromLatin1(specs.at(i).key))) {
                invalidLabels.append(colorDisplayName(i));
            }
        }
        const QString text = tr("[失败] 保存编辑：颜色输入无效（%1），请输入 #RRGGBB 或 #RRGGBBAA。")
                                 .arg(invalidLabels.join(tr("、")));
        showResult(text, false);
        emitMessage(text, false);
        return;
    }
    QString error;
    if (!SkinStore::validateDraft(draft_, &error)) {
        const QString text = tr("[失败] 保存编辑：%1").arg(error);
        showResult(text, false);
        emitMessage(text, false);
        return;
    }
    const QString id = selectedId_;
    const QString name = selectionDisplayName();
    const SkinDraft draft = draft_;
    const bool apply = saveApplyCheck_ && saveApplyCheck_->isChecked();
    executeOperation(apply ? tr("保存并应用编辑“%1”").arg(name) : tr("保存编辑“%1”").arg(name),
                     [this, id, draft, apply](bool force) { return store_->saveTheme(id, draft, apply, force); });
}

void SkinPage::chooseRolePng(int role)
{
    if (!canEditNow() || role < 0 || role >= kSkinImageRoleCount) {
        return;
    }
    const auto index = static_cast<size_t>(role);
    if (draft_.modes[index] != SkinImageMode::Custom) {
        return;
    }
    const QString path = choosePath(false, tr("选择图片（%1）").arg(roleDisplayName(role)), paths_.home(),
                                    tr("图片文件 (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tif *.tiff)"));
    if (path.isEmpty()) {
        return;
    }
    LoadedImage loaded;
    QString error;
    if (!loadImageForSkin(path, &loaded, &error)) {
        const QString text = tr("[失败] 选择图片：%1").arg(error);
        showResult(text, false);
        emitMessage(text, false);
        return;
    }
    SkinCustomImage &ci = draft_.customImages[index];
    ci.data = loaded.pngBytes;
    ci.sourcePath = path;
    ci.fileName = loaded.fileName;
    const QString text = loaded.converted
        ? tr("[成功] 已为图片组“%1”选择图片：%2（已转换为 PNG，尚未保存）")
              .arg(roleDisplayName(role), ci.fileName)
        : tr("[成功] 已为图片组“%1”选择图片：%2（尚未保存）")
              .arg(roleDisplayName(role), ci.fileName);
    showResult(text, true);
    emitMessage(text, true);
    updateRoleEditors();
    updateActionStates();
    updatePreview();
}

void SkinPage::resetRole(int role)
{
    if (!canEditNow() || role < 0 || role >= kSkinImageRoleCount) {
        return;
    }
    const auto index = static_cast<size_t>(role);
    draft_.modes[index] = loadedDraft_.modes[index];
    draft_.recipes.roles[index] = loadedDraft_.recipes.roles[index];
    draft_.customImages[index] = loadedDraft_.customImages[index];
    // 该图片组的填充色同时是颜色编辑项：一并恢复到读取时的值，保持颜色输入框、主题键与配方一致。
    const QList<ColorSpec> &specs = colorSpecs();
    for (int c = 0; c < specs.size(); ++c) {
        if (specs.at(c).syncRole != role) {
            continue;
        }
        const QString key = QString::fromLatin1(specs.at(c).key);
        const QString baseline = loadedDraft_.theme.value(key);
        draft_.theme.setValue(key, baseline);
        invalidColorKeys_.removeAll(key);
        setColorEditText(c, baseline);
    }
    const QString text = tr("已重置图片组“%1”为读取时的设置（尚未保存）。").arg(roleDisplayName(role));
    showResult(text, true);
    emitMessage(text, true);
    updateRoleEditors();
    updateActionStates();
    updatePreview();
}

void SkinPage::onRoleModeChanged(int role, int comboIndex)
{
    if (role < 0 || role >= kSkinImageRoleCount) {
        return;
    }
    if (selectedKind_ == SelectionKind::None || !canEditNow()) {
        updateRoleEditors();
        return;
    }
    SkinImageMode mode = SkinImageMode::Generated;
    if (comboIndex == 1) {
        mode = SkinImageMode::Native;
    } else if (comboIndex == 2) {
        mode = SkinImageMode::Custom;
    }
    const auto index = static_cast<size_t>(role);
    if (draft_.modes[index] == mode) {
        return;
    }
    if (mode == SkinImageMode::Generated) {
        QString error;
        const QImage image = skinGenerateRoleImage(static_cast<SkinImageRole>(role), draft_.recipes.roles[index], &error);
        if (image.isNull()) {
            const QString text = tr("[失败] 图片组“%1”无法生成：%2")
                                     .arg(roleDisplayName(role), error.isEmpty() ? tr("配方非法") : error);
            showResult(text, false);
            emitMessage(text, false);
            updateRoleEditors();
            return;
        }
    }
    draft_.modes[index] = mode;
    showResult(tr("图片组“%1”已切换为“%2”（尚未保存）。").arg(roleDisplayName(role), modeDisplayName(mode)), true);
    updateRoleEditors();
    updateActionStates();
    updatePreview();
}

// ---------------------------------------------------------------------------
// 软键盘背景（Onboard）：独立于 fcitx5 皮肤库的框架/事务状态；只写用户 XDG 配置目录
// ---------------------------------------------------------------------------

void SkinPage::refreshOnboard()
{
    onboardStatus_ = background_.status(qMax(kOnboardPreviewWidth, kOnboardPreviewHeight));
    const QString path = background_.path();

    if (onboardStatusLabel_) {
        QString text;
        QString tip = path.isEmpty() ? QString() : path + tr("\n重启 Onboard 后生效");
        switch (onboardStatus_.state) {
        case OnboardBackgroundStatus::State::NotSet:
            text = tr("使用默认背景");
            break;
        case OnboardBackgroundStatus::State::Present: {
            QString sizeText;
            if (onboardStatus_.size < 1024) {
                sizeText = tr("%1 字节").arg(onboardStatus_.size);
            } else if (onboardStatus_.size < 1024 * 1024) {
                sizeText = tr("%1 KiB").arg(QString::number(onboardStatus_.size / 1024.0, 'f', 1));
            } else {
                sizeText = tr("%1 MiB").arg(QString::number(onboardStatus_.size / (1024.0 * 1024.0), 'f', 2));
            }
            text = tr("已设置 · %1").arg(onboardStatus_.fileName);
            tip = tr("%1\n%2 · 重启 Onboard 后生效").arg(onboardStatus_.path, sizeText);
            break;
        }
        case OnboardBackgroundStatus::State::Unusable:
            text = tr("不可用");
            tip = onboardStatus_.error;
            break;
        }
        onboardStatusLabel_->setText(text);
        onboardStatusLabel_->setToolTip(tip);
    }
    if (onboardPreview_) {
        switch (onboardStatus_.state) {
        case OnboardBackgroundStatus::State::NotSet:
            onboardPreview_->setPixmap(QPixmap());
            onboardPreview_->setText(tr("未设置"));
            break;
        case OnboardBackgroundStatus::State::Present:
            if (onboardStatus_.preview.isNull()) {
                onboardPreview_->setPixmap(QPixmap());
                onboardPreview_->setText(tr("无预览"));
            } else {
                onboardPreview_->setText(QString());
                onboardPreview_->setPixmap(QPixmap::fromImage(onboardStatus_.preview));
            }
            break;
        case OnboardBackgroundStatus::State::Unusable:
            onboardPreview_->setPixmap(QPixmap());
            onboardPreview_->setText(tr("不可用"));
            break;
        }
    }
    updateOnboardActions();
}

void SkinPage::updateOnboardActions()
{
    QString writeReason;
    const bool dirWritable = background_.writable(&writeReason);
    const bool canWrite = !offline_ && dirWritable;
    const QString disabledReason = offline_ ? tr("离线模式下写入已禁用。")
                                            : (dirWritable ? QString()
                                                           : tr("当前无法写入软键盘背景：%1").arg(writeReason));
    if (onboardChooseBtn_) {
        onboardChooseBtn_->setEnabled(canWrite);
        onboardChooseBtn_->setToolTip(canWrite
                                          ? tr("选择 PNG/JPG/JPEG/WebP/BMP/GIF/TIFF 图片（非 PNG 经系统 ffmpeg 转换，"
                                               "结果 ≤2 MiB、≤4096×4096；符号链接会被拒绝），校验后原子替换背景文件。")
                                          : disabledReason);
    }
    if (onboardClearBtn_) {
        const bool canClear = canWrite && onboardStatus_.canClear;
        QString reason;
        if (offline_) {
            reason = tr("离线模式下写入已禁用。");
        } else if (!dirWritable) {
            reason = disabledReason;
        } else if (!onboardStatus_.canClear) {
            reason = tr("当前没有可清除的背景文件。");
        }
        onboardClearBtn_->setEnabled(canClear);
        onboardClearBtn_->setToolTip(canClear
                                         ? tr("仅删除背景文件本身（不删除目录），Onboard 恢复默认背景。")
                                         : reason);
    }
}

void SkinPage::chooseOnboardPng()
{
    if (offline_) {
        return;
    }
    QString writeReason;
    if (!background_.writable(&writeReason)) {
        const QString text = tr("[失败] 设置软键盘背景：%1").arg(writeReason);
        showResult(text, false);
        emitMessage(text, false);
        return;
    }
    const QString source = choosePath(false, tr("选择软键盘背景图片"), paths_.home(),
                                      tr("图片文件 (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tif *.tiff)"));
    if (source.isEmpty()) {
        return;
    }
    LoadedImage loaded;
    QString error;
    if (!loadImageForSkin(source, &loaded, &error)) {
        const QString text = tr("[失败] 设置软键盘背景：%1").arg(error);
        showResult(text, false);
        emitMessage(text, false);
        return;
    }
    if (!background_.savePngBytes(loaded.pngBytes, &error)) {
        const QString text = tr("[失败] 设置软键盘背景：%1").arg(error);
        showResult(text, false);
        emitMessage(text, false);
        return;
    }
    refreshOnboard();
    const QString text = loaded.converted
        ? tr("[成功] 已设置软键盘背景：%1（由 %2 转换为 PNG，重启 Onboard 后生效）")
              .arg(loaded.fileName, QFileInfo(source).fileName())
        : tr("[成功] 已设置软键盘背景：%1（重启 Onboard 后生效）").arg(loaded.fileName);
    showResult(text, true);
    emitMessage(text, true);
}

void SkinPage::clearOnboardBackground()
{
    if (offline_) {
        return;
    }
    QString error;
    if (!background_.clear(&error)) {
        const QString text = tr("[失败] 清除软键盘背景：%1").arg(error);
        showResult(text, false);
        emitMessage(text, false);
        refreshOnboard();
        return;
    }
    refreshOnboard();
    const QString text = tr("[成功] 已清除软键盘背景（Onboard 恢复默认背景；重启 Onboard 后生效）");
    showResult(text, true);
    emitMessage(text, true);
}

} // namespace t9
