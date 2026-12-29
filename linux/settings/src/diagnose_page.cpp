// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心“诊断与修复”页实现：诊断只读；修复通过 SettingsService 执行，并在执行前确认。
#include "diagnose_page.h"

#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QItemSelectionModel>
#include <QModelIndex>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStandardItemModel>
#include <QStyle>
#include <QVBoxLayout>
#include <QWidget>

#include <DDialog>
#include <DFontSizeManager>
#include <DFrame>
#include <DLabel>
#include <DListView>
#include <DPalette>
#include <DPushButton>
#include <DStandardItem>
#include <DStyledItemDelegate>
#include <DSuggestButton>

#include "settings_service.h"

using namespace Dtk::Widget;

namespace t9 {
namespace {

constexpr int kListRowHeight = 42;

QString diagnoseResultText(const QString &title, bool ok, const QString &detail, const QStringList &warnings)
{
    QString text = (ok ? QCoreApplication::translate("DiagnosePage", "成功：%1")
                       : QCoreApplication::translate("DiagnosePage", "失败：%1"))
                       .arg(title);
    if (!detail.isEmpty())
        text += QCoreApplication::translate("DiagnosePage", "（%1）").arg(detail);
    for (const QString &warning : warnings) {
        if (!warning.isEmpty())
            text += QLatin1Char('\n') + QCoreApplication::translate("DiagnosePage", "提示：%1").arg(warning);
    }
    return text;
}

Dtk::Widget::DLabel *diagnoseMakeHeading(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T4, QFont::DemiBold);
    return label;
}

Dtk::Widget::DLabel *diagnoseMakeDescription(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setForegroundRole(DPalette::TextTips);
    label->setWordWrap(true);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

Dtk::Widget::DLabel *diagnoseMakeValue(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

QIcon diagnoseStatusIcon(DiagnosticLevel level, const QPalette &palette)
{
    const Dtk::Gui::DPalette dp(palette);
    QColor color = dp.color(DPalette::TextTips);
    if (level == DiagnosticLevel::Ok)
        color = palette.color(QPalette::Active, QPalette::Highlight);
    else if (level == DiagnosticLevel::Warning || level == DiagnosticLevel::Error)
        color = dp.color(DPalette::TextWarning);

    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    pixmap.setDevicePixelRatio(2.0);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(color, 1.4);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    if (level == DiagnosticLevel::Ok) {
        painter.drawEllipse(QRectF(2.2, 2.2, 11.6, 11.6));
        QPainterPath check;
        check.moveTo(5.0, 8.2);
        check.lineTo(7.1, 10.3);
        check.lineTo(11.1, 5.8);
        painter.drawPath(check);
    } else if (level == DiagnosticLevel::Info) {
        painter.drawEllipse(QRectF(2.2, 2.2, 11.6, 11.6));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(8, 5.4), 0.9, 0.9);
        painter.setPen(pen);
        painter.drawLine(QPointF(8, 7.4), QPointF(8, 11.2));
    } else {
        QPainterPath triangle;
        triangle.moveTo(8, 2.4);
        triangle.lineTo(14.2, 13.2);
        triangle.lineTo(1.8, 13.2);
        triangle.closeSubpath();
        painter.drawPath(triangle);
        painter.drawLine(QPointF(8, 6.0), QPointF(8, 9.6));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(8, 11.4), 0.75, 0.75);
    }
    painter.end();
    return QIcon(pixmap);
}

} // namespace

DiagnosePage::DiagnosePage(const XdgPaths &paths, bool offline, QWidget *parent)
    : SettingsPage(parent), paths_(paths), offline_(offline)
{
    setObjectName(QStringLiteral("diagnosePage"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(10);

    auto *header = new QHBoxLayout;
    header->setSpacing(8);
    header->addWidget(diagnoseMakeHeading(tr("诊断与修复"), this));
    header->addStretch(1);
    recheckBtn_ = new Dtk::Widget::DPushButton(tr("重新检查"), this);
    recheckBtn_->setObjectName(QStringLiteral("diagnoseRecheckButton"));
    recheckBtn_->setAccessibleName(tr("重新检查"));
    repairBtn_ = new Dtk::Widget::DPushButton(tr("执行修复"), this);
    repairBtn_->setObjectName(QStringLiteral("diagnoseRepairButton"));
    repairBtn_->setAccessibleName(tr("执行修复"));
    repairBtn_->setEnabled(false);
    repairAllBtn_ = new Dtk::Widget::DSuggestButton(tr("一键修复"), this);
    repairAllBtn_->setObjectName(QStringLiteral("diagnoseRepairAllButton"));
    repairAllBtn_->setAccessibleName(tr("一键修复全部异常项"));
    repairAllBtn_->setEnabled(false);
    registerBusyButton(recheckBtn_);
    registerBusyButton(repairBtn_);
    registerBusyButton(repairAllBtn_);
    header->addWidget(recheckBtn_);
    header->addWidget(repairBtn_);
    header->addWidget(repairAllBtn_);
    root->addLayout(header);

    summaryLabel_ = diagnoseMakeValue(QStringLiteral("—"), this);
    summaryLabel_->setObjectName(QStringLiteral("diagnoseSummary"));
    summaryLabel_->setWordWrap(false);
    summaryLabel_->setForegroundRole(DPalette::TextTips);
    root->addWidget(summaryLabel_);

    list_ = new Dtk::Widget::DListView(this);
    list_->setObjectName(QStringLiteral("diagnoseList"));
    list_->setAccessibleName(tr("诊断检查列表"));
    list_->setItemDelegate(new Dtk::Widget::DStyledItemDelegate(list_));
    list_->setBackgroundType(static_cast<DStyledItemDelegate::BackgroundType>(
        DStyledItemDelegate::RoundedBackground | DStyledItemDelegate::NoNormalState));
    list_->setModel(new QStandardItemModel(list_));
    list_->setFrameShape(QFrame::NoFrame);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    list_->setUniformItemSizes(true);
    list_->setItemSize(QSize(640, kListRowHeight));
    list_->setItemMargins(QMargins(6, 0, 6, 0));
    list_->setItemSpacing(2);
    list_->setItemRadius(8);
    list_->setIconSize(QSize(16, 16));
    list_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    list_->setMinimumHeight(220);
    list_->viewport()->installEventFilter(this);
    root->addWidget(list_, 1);

    auto *detailPanel = new Dtk::Widget::DFrame(this);
    detailPanel->setObjectName(QStringLiteral("diagnoseDetailPanel"));
    detailPanel->setFrameRounded(true);
    detailPanel->setBackgroundRole(DPalette::ItemBackground);
    auto *detailLayout = new QVBoxLayout(detailPanel);
    detailLayout->setContentsMargins(16, 10, 16, 10);
    detailLayout->setSpacing(4);

    detailMeta_ = diagnoseMakeDescription(QString(), detailPanel);
    detailMeta_->setObjectName(QStringLiteral("diagnoseDetailMeta"));
    detailLayout->addWidget(detailMeta_);

    detailTitle_ = new Dtk::Widget::DLabel(tr("选择一项查看详情"), detailPanel);
    detailTitle_->setObjectName(QStringLiteral("diagnoseDetailTitle"));
    detailTitle_->setForegroundRole(DPalette::TextTitle);
    detailTitle_->setWordWrap(true);
    DFontSizeManager::instance()->bind(detailTitle_, DFontSizeManager::T6, QFont::DemiBold);
    detailLayout->addWidget(detailTitle_);

    detailText_ = diagnoseMakeValue(QString(), detailPanel);
    detailText_->setObjectName(QStringLiteral("diagnoseDetailText"));
    detailText_->setVisible(false);
    detailLayout->addWidget(detailText_);

    actionLabel_ = diagnoseMakeDescription(QString(), detailPanel);
    actionLabel_->setObjectName(QStringLiteral("diagnoseAction"));
    actionLabel_->setVisible(false);
    detailLayout->addWidget(actionLabel_);
    root->addWidget(detailPanel);

    resultLabel_ = diagnoseMakeValue(QString(), this);
    resultLabel_->setObjectName(QStringLiteral("diagnoseResult"));
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);

    connect(recheckBtn_, &Dtk::Widget::DPushButton::clicked, this, [this]() {
        if (isBusy())
            return;
        PageBusyGuard guard(this, tr("正在重新检查…"));
        if (!guard.active())
            return;
        if (onEnvironmentChanged)
            onEnvironmentChanged();
        else
            refresh();
        if (onMessage)
            onMessage(tr("检查完成"), true);
    });
    connect(repairBtn_, &Dtk::Widget::DPushButton::clicked, this, [this]() { runSelectedRepair(); });
    connect(repairAllBtn_, &Dtk::Widget::DSuggestButton::clicked, this, [this]() { runAllRepairs(); });
    connect(list_->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &current, const QModelIndex &) {
                updateDetail(current.isValid() ? current.row() : -1);
                updateRepairButtons();
            });

    refresh();
}

bool DiagnosePage::eventFilter(QObject *watched, QEvent *event)
{
    if (list_ && watched == list_->viewport() && event->type() == QEvent::Resize)
        syncListItemSize();
    return SettingsPage::eventFilter(watched, event);
}

void DiagnosePage::syncListItemSize()
{
    if (!list_)
        return;
    const int width = qMax(80, list_->viewport()->width());
    if (list_->itemSize().width() != width || list_->itemSize().height() != kListRowHeight)
        list_->setItemSize(QSize(width, kListRowHeight));
}

void DiagnosePage::setEnvironment(const Environment &environment)
{
    environment_ = environment;
    refresh();
}

void DiagnosePage::refresh()
{
    const int previousRow = list_->currentIndex().isValid() ? list_->currentIndex().row() : -1;

    report_ = Diagnostics(paths_, environment_).collect(!offline_);

    auto *listModel = qobject_cast<QStandardItemModel *>(list_->model());
    {
        const QSignalBlocker listBlocker(list_);
        const QSignalBlocker selectionBlocker(list_->selectionModel());
        if (listModel) {
            listModel->clear();
            for (const DiagnosticItem &item : report_.items) {
                auto *row = new Dtk::Widget::DStandardItem(
                    QStringLiteral("%1 · %2").arg(item.group, item.title));
                row->setFontSize(DFontSizeManager::T8);
                row->setEditable(false);
                row->setIcon(diagnoseStatusIcon(item.level, palette()));
                switch (item.level) {
                case DiagnosticLevel::Error:
                case DiagnosticLevel::Warning:
                    row->setTextColorRole(DPalette::TextWarning);
                    break;
                case DiagnosticLevel::Info:
                case DiagnosticLevel::Ok:
                    row->setTextColorRole(DPalette::TextTitle);
                    break;
                }
                const QString level = Diagnostics::levelName(item.level);
                row->setToolTip(item.detail.isEmpty() ? level : level + QStringLiteral("：") + item.detail);
                row->setData(level, Qt::UserRole);
                listModel->appendRow(row);
            }
        }
        syncListItemSize();
    }

    int row = previousRow;
    if (row < 0 || row >= report_.items.size())
        row = report_.items.isEmpty() ? -1 : 0;
    if (row >= 0 && list_->model()) {
        const QModelIndex index = list_->model()->index(row, 0);
        list_->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
        list_->scrollTo(index);
    }
    updateDetail(row);
    updateRepairButtons();

    const int errors = report_.count(DiagnosticLevel::Error);
    const int warnings = report_.count(DiagnosticLevel::Warning);
    const int issues = errors + warnings;
    const int total = report_.items.size();
    if (issues == 0) {
        summaryLabel_->setText(tr("未发现问题 · 共 %1 项检查").arg(total));
        summaryLabel_->setForegroundRole(DPalette::TextTips);
    } else {
        summaryLabel_->setText(tr("发现 %1 个问题 · 共 %2 项检查").arg(issues).arg(total));
        summaryLabel_->setForegroundRole(DPalette::TextWarning);
    }
    summaryLabel_->setToolTip(tr("错误 %1 · 警告 %2 · 提示 %3 · 正常 %4")
                                  .arg(errors)
                                  .arg(warnings)
                                  .arg(report_.count(DiagnosticLevel::Info))
                                  .arg(report_.count(DiagnosticLevel::Ok)));
}

void DiagnosePage::updateDetail(int row)
{
    const bool valid = row >= 0 && row < report_.items.size();
    if (!valid) {
        detailMeta_->setText(QString());
        detailTitle_->setText(tr("选择一项查看详情"));
        detailText_->setText(QString());
        detailText_->setVisible(false);
        actionLabel_->setText(QString());
        actionLabel_->setVisible(false);
        return;
    }
    const DiagnosticItem &item = report_.items.at(row);
    detailMeta_->setText(tr("%1 · %2").arg(item.group, Diagnostics::levelName(item.level)));
    detailTitle_->setText(item.title);
    detailText_->setText(item.detail);
    detailText_->setVisible(!item.detail.isEmpty());
    if (item.repairAction.isEmpty()) {
        actionLabel_->setText(QString());
        actionLabel_->setVisible(false);
    } else {
        actionLabel_->setText(tr("可用修复：%1").arg(Diagnostics::repairActionLabel(item.repairAction)));
        actionLabel_->setVisible(true);
    }
}

QString DiagnosePage::selectedRepairAction() const
{
    if (!list_ || !list_->currentIndex().isValid())
        return QString();
    const int row = list_->currentIndex().row();
    if (row < 0 || row >= report_.items.size())
        return QString();
    return report_.items.at(row).repairAction;
}

QStringList DiagnosePage::pendingRepairActions() const
{
    return report_.orderedRepairActions();
}

void DiagnosePage::updateRepairButtons()
{
    if (!repairBtn_ || !repairAllBtn_)
        return;
    const bool hasAction = !selectedRepairAction().isEmpty();
    repairBtn_->setEnabled(!offline_ && hasAction);
    if (offline_)
        repairBtn_->setToolTip(tr("离线模式下禁用修复"));
    else if (!hasAction)
        repairBtn_->setToolTip(tr("当前项没有可执行的修复"));
    else
        repairBtn_->setToolTip(tr("执行所选修复"));

    const QStringList actions = pendingRepairActions();
    const bool hasBatch = !actions.isEmpty();
    repairAllBtn_->setEnabled(!offline_ && hasBatch);
    if (offline_)
        repairAllBtn_->setToolTip(tr("离线模式下禁用修复"));
    else if (!hasBatch)
        repairAllBtn_->setToolTip(tr("没有可一键修复的异常项"));
    else
        repairAllBtn_->setToolTip(tr("一键修复全部异常项（%1 项）").arg(actions.size()));
}

bool DiagnosePage::confirmRepair(const QString &checkTitle, const QString &actionLabel,
                                 const QString &detail)
{
    Q_UNUSED(detail);
    const QString title = tr("确认修复");
    const QString message = tr("将对“%1”执行：%2。\n操作仅影响当前用户配置。").arg(checkTitle, actionLabel);
    const QString confirmText = tr("执行修复");

    if (confirmHandler_)
        return confirmHandler_(title, message, confirmText);

    DDialog dialog(title, message, this);
    dialog.setWordWrapMessage(true);
    dialog.setIcon(QIcon::fromTheme(QStringLiteral("dialog-warning"),
                                    style()->standardIcon(QStyle::SP_MessageBoxWarning)));
    // 默认按钮为“取消”，避免回车直接执行修复动作。
    dialog.addButton(tr("取消"), true, DDialog::ButtonNormal);
    dialog.addButton(confirmText, false, DDialog::ButtonWarning);
    return dialog.exec() == 1;
}

bool DiagnosePage::confirmRepairAll(const QStringList &actions)
{
    QStringList lines;
    for (int i = 0; i < actions.size(); ++i) {
        lines.append(tr("%1. %2").arg(i + 1).arg(Diagnostics::repairActionLabel(actions.at(i))));
    }
    const QString title = tr("确认一键修复");
    const QString message = tr("将按顺序修复全部可自动处理的异常项：\n%1\n\n"
                               "打开部署安装器后需在安装器中确认完成；其余操作仅影响当前用户配置。")
                                .arg(lines.join(QLatin1Char('\n')));
    const QString confirmText = tr("全部修复");

    if (confirmHandler_)
        return confirmHandler_(title, message, confirmText);

    DDialog dialog(title, message, this);
    dialog.setWordWrapMessage(true);
    dialog.setIcon(QIcon::fromTheme(QStringLiteral("dialog-warning"),
                                    style()->standardIcon(QStyle::SP_MessageBoxWarning)));
    // 默认按钮为“取消”，避免回车直接执行批量修复动作。
    dialog.addButton(tr("取消"), true, DDialog::ButtonNormal);
    dialog.addButton(confirmText, false, DDialog::ButtonWarning);
    return dialog.exec() == 1;
}

void DiagnosePage::runSelectedRepair()
{
    if (offline_ || isBusy())
        return;
    const int row = list_->currentIndex().isValid() ? list_->currentIndex().row() : -1;
    if (row < 0 || row >= report_.items.size())
        return;
    const DiagnosticItem item = report_.items.at(row);
    if (item.repairAction.isEmpty())
        return;

    const QString label = Diagnostics::repairActionLabel(item.repairAction);
    if (!confirmRepair(item.title, label, item.detail)) {
        if (onMessage)
            onMessage(tr("已取消修复"), true);
        return;
    }

    PageBusyGuard guard(this, tr("正在执行修复：%1…").arg(label));
    if (!guard.active())
        return;
    OperationResult result;
    try {
        SettingsService service(paths_, environment_);
        result = service.repair(item.repairAction);
    } catch (...) {
        throw;
    }

    const QString text = diagnoseResultText(result.title, result.ok, result.detail, result.warnings);
    resultLabel_->setForegroundRole(result.ok ? DPalette::TextTitle : DPalette::TextWarning);
    resultLabel_->setText(text);
    resultLabel_->setVisible(true);
    if (onMessage)
        onMessage(text, result.ok);
    if (onEnvironmentChanged)
        onEnvironmentChanged();
    else
        refresh();
    updateRepairButtons();
}

void DiagnosePage::runAllRepairs()
{
    if (offline_ || isBusy())
        return;
    const QStringList actions = pendingRepairActions();
    if (actions.isEmpty())
        return;

    if (!confirmRepairAll(actions)) {
        if (onMessage)
            onMessage(tr("已取消修复"), true);
        return;
    }

    PageBusyGuard guard(this, tr("正在一键修复 %1 项异常…").arg(actions.size()));
    if (!guard.active())
        return;

    SettingsService service(paths_, environment_);
    QStringList lines;
    int succeeded = 0;
    int failed = 0;
    for (const QString &action : actions) {
        const QString label = Diagnostics::repairActionLabel(action);
        OperationResult result;
        try {
            result = service.repair(action);
        } catch (...) {
            throw;
        }
        if (result.ok) {
            ++succeeded;
            lines.append(tr("成功：%1").arg(label));
        } else {
            ++failed;
            const QString detail = result.detail.trimmed();
            lines.append(detail.isEmpty() ? tr("失败：%1").arg(label)
                                          : tr("失败：%1（%2）").arg(label, detail));
        }
        for (const QString &warning : result.warnings) {
            if (!warning.trimmed().isEmpty())
                lines.append(tr("提示：%1").arg(warning.trimmed()));
        }
    }

    const bool allOk = failed == 0;
    const QString summary = tr("一键修复完成：成功 %1 项，失败 %2 项").arg(succeeded).arg(failed);
    QString text = summary;
    if (!lines.isEmpty())
        text += QLatin1Char('\n') + lines.join(QLatin1Char('\n'));
    resultLabel_->setForegroundRole(allOk ? DPalette::TextTitle : DPalette::TextWarning);
    resultLabel_->setText(text);
    resultLabel_->setVisible(true);
    if (onMessage)
        onMessage(summary, allOk);
    if (onEnvironmentChanged)
        onEnvironmentChanged();
    else
        refresh();
    updateRepairButtons();
}

} // namespace t9
