// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心“诊断与修复”页实现：诊断只读；修复通过 SettingsService 执行，并在执行前二次确认。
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

constexpr int kListRowHeight = 40;

QString diagnoseResultText(const QString &title, bool ok, const QString &detail, const QStringList &warnings)
{
    QString text;
    if (ok) {
        text = detail.isEmpty()
            ? QCoreApplication::translate("DiagnosePage", "[成功] %1").arg(title)
            : QCoreApplication::translate("DiagnosePage", "[成功] %1：%2").arg(title, detail);
    } else {
        text = detail.isEmpty()
            ? QCoreApplication::translate("DiagnosePage", "[失败] %1").arg(title)
            : QCoreApplication::translate("DiagnosePage", "[失败] %1：%2").arg(title, detail);
    }
    for (const QString &warning : warnings) {
        if (!warning.isEmpty())
            text += QCoreApplication::translate("DiagnosePage", "\n提示：%1").arg(warning);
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

} // namespace

DiagnosePage::DiagnosePage(const XdgPaths &paths, bool offline, QWidget *parent)
    : SettingsPage(parent), paths_(paths), offline_(offline)
{
    setObjectName(QStringLiteral("diagnosePage"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(10);

    root->addWidget(diagnoseMakeHeading(tr("诊断与修复"), this));
    root->addWidget(diagnoseMakeDescription(
        tr("只读检查运行环境、Rime 数据、方案状态与屏幕键盘；执行修复前会请求确认。"), this));

    offlineNote_ = new Dtk::Widget::DLabel(
        tr("离线模式：仅执行只读文件检查，修复动作已禁用。"), this);
    offlineNote_->setObjectName(QStringLiteral("diagnoseOfflineNote"));
    offlineNote_->setWordWrap(true);
    offlineNote_->setForegroundRole(DPalette::TextWarning);
    DFontSizeManager::instance()->bind(offlineNote_, DFontSizeManager::T8);
    offlineNote_->setVisible(offline_);
    root->addWidget(offlineNote_);

    auto *topRow = new QHBoxLayout;
    topRow->setSpacing(10);
    summaryLabel_ = diagnoseMakeValue(QStringLiteral("—"), this);
    summaryLabel_->setObjectName(QStringLiteral("diagnoseSummary"));
    recheckBtn_ = new Dtk::Widget::DPushButton(tr("重新检查"), this);
    recheckBtn_->setObjectName(QStringLiteral("diagnoseRecheckButton"));
    recheckBtn_->setAccessibleName(tr("重新检查"));
    repairBtn_ = new Dtk::Widget::DSuggestButton(tr("执行所选修复"), this);
    repairBtn_->setObjectName(QStringLiteral("diagnoseRepairButton"));
    repairBtn_->setAccessibleName(tr("执行所选修复"));
    repairBtn_->setEnabled(false);
    registerBusyButton(recheckBtn_);
    registerBusyButton(repairBtn_);
    topRow->addWidget(summaryLabel_, 1);
    topRow->addWidget(recheckBtn_);
    topRow->addWidget(repairBtn_);
    root->addLayout(topRow);

    list_ = new Dtk::Widget::DListView(this);
    list_->setObjectName(QStringLiteral("diagnoseList"));
    list_->setAccessibleName(tr("诊断检查列表"));
    // 显式挂载 DTK 的 DStyledItemDelegate，让条目背景、行高与文字颜色角色完全遵循 DTK 规范。
    list_->setItemDelegate(new Dtk::Widget::DStyledItemDelegate(list_));
    // 与外壳导航一致，使用 QStandardItemModel + DStandardItem，让委托按条目字体级别绘制，
    // 避免 DVariantListModel 对所有角色返回同一段文本导致字体/颜色角色被误判。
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
    list_->setBackgroundType(DStyledItemDelegate::RoundedBackground);
    list_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    list_->setMinimumHeight(240);
    list_->viewport()->installEventFilter(this);
    root->addWidget(list_, 1);

    // 详情面板：分组、级别、标题、完整详情与可用修复。
    auto *detailPanel = new Dtk::Widget::DFrame(this);
    detailPanel->setObjectName(QStringLiteral("diagnoseDetailPanel"));
    detailPanel->setFrameRounded(true);
    detailPanel->setBackgroundRole(DPalette::ItemBackground);
    auto *detailLayout = new QVBoxLayout(detailPanel);
    detailLayout->setContentsMargins(16, 12, 16, 12);
    detailLayout->setSpacing(6);

    auto *metaRow = new QHBoxLayout;
    metaRow->setSpacing(16);
    detailGroup_ = diagnoseMakeDescription(tr("分组：—"), detailPanel);
    detailGroup_->setObjectName(QStringLiteral("diagnoseDetailGroup"));
    detailLevel_ = diagnoseMakeDescription(tr("级别：—"), detailPanel);
    detailLevel_->setObjectName(QStringLiteral("diagnoseDetailLevel"));
    metaRow->addWidget(detailGroup_);
    metaRow->addWidget(detailLevel_);
    metaRow->addStretch(1);
    detailLayout->addLayout(metaRow);

    detailTitle_ = new Dtk::Widget::DLabel(tr("选择一项查看完整说明。"), detailPanel);
    detailTitle_->setObjectName(QStringLiteral("diagnoseDetailTitle"));
    detailTitle_->setForegroundRole(DPalette::TextTitle);
    detailTitle_->setWordWrap(true);
    DFontSizeManager::instance()->bind(detailTitle_, DFontSizeManager::T6, QFont::DemiBold);
    detailLayout->addWidget(detailTitle_);

    detailText_ = diagnoseMakeValue(QString(), detailPanel);
    detailText_->setObjectName(QStringLiteral("diagnoseDetailText"));
    detailText_->setVisible(false);
    detailLayout->addWidget(detailText_);

    actionLabel_ = diagnoseMakeDescription(tr("可用修复：无"), detailPanel);
    actionLabel_->setObjectName(QStringLiteral("diagnoseAction"));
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
            onMessage(offline_ ? tr("已按离线模式重新检查") : tr("诊断检查已完成"), true);
    });
    connect(repairBtn_, &Dtk::Widget::DSuggestButton::clicked, this, [this]() { runSelectedRepair(); });
    connect(list_->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &current, const QModelIndex &) {
                updateDetail(current.isValid() ? current.row() : -1);
                updateRepairButton();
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
                    tr("[%1] %2 · %3")
                        .arg(Diagnostics::levelName(item.level), item.group, item.title));
                row->setFontSize(DFontSizeManager::T8);
                row->setEditable(false);
                switch (item.level) {
                case DiagnosticLevel::Error:
                case DiagnosticLevel::Warning:
                    row->setTextColorRole(DPalette::TextWarning);
                    break;
                case DiagnosticLevel::Info:
                    row->setTextColorRole(DPalette::TextTips);
                    break;
                case DiagnosticLevel::Ok:
                    row->setTextColorRole(DPalette::TextTitle);
                    break;
                }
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
    updateRepairButton();

    summaryLabel_->setText(tr("共 %1 项检查：错误 %2 · 警告 %3 · 提示 %4 · 正常 %5")
                               .arg(report_.items.size())
                               .arg(report_.count(DiagnosticLevel::Error))
                               .arg(report_.count(DiagnosticLevel::Warning))
                               .arg(report_.count(DiagnosticLevel::Info))
                               .arg(report_.count(DiagnosticLevel::Ok)));
}

void DiagnosePage::updateDetail(int row)
{
    const bool valid = row >= 0 && row < report_.items.size();
    if (!valid) {
        detailGroup_->setText(tr("分组：—"));
        detailLevel_->setText(tr("级别：—"));
        detailTitle_->setText(tr("选择一项查看完整说明。"));
        detailText_->setText(QString());
        detailText_->setVisible(false);
        actionLabel_->setText(tr("可用修复：无"));
        return;
    }
    const DiagnosticItem &item = report_.items.at(row);
    detailGroup_->setText(tr("分组：%1").arg(item.group));
    detailLevel_->setText(tr("级别：%1").arg(Diagnostics::levelName(item.level)));
    detailTitle_->setText(item.title);
    detailText_->setText(item.detail.isEmpty() ? tr("无详情") : item.detail);
    detailText_->setVisible(true);
    actionLabel_->setText(item.repairAction.isEmpty()
                              ? tr("可用修复：无")
                              : tr("可用修复：%1")
                                    .arg(Diagnostics::repairActionLabel(item.repairAction)));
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

void DiagnosePage::updateRepairButton()
{
    const bool hasAction = !selectedRepairAction().isEmpty();
    repairBtn_->setEnabled(!offline_ && hasAction);
    if (offline_)
        repairBtn_->setToolTip(tr("离线模式（--offline / --screenshot）下禁用写入与外部命令"));
    else if (!hasAction)
        repairBtn_->setToolTip(tr("当前项没有可直接执行的修复动作"));
    else
        repairBtn_->setToolTip(tr("执行所选修复动作（会先请求确认）"));
}

bool DiagnosePage::confirmRepair(const QString &checkTitle, const QString &actionLabel,
                                 const QString &detail)
{
    const QString title = tr("确认执行修复");
    QString message = tr("将对“%1”执行修复：%2。").arg(checkTitle, actionLabel);
    if (!detail.isEmpty())
        message += QStringLiteral("\n\n") + detail;
    message += QStringLiteral("\n\n");
    message += tr("该操作只写入用户 XDG 目录，或通过公开接口调用输入法 / Onboard；"
                  "不修改系统共享文件，不拦截或合成系统按键。");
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
            onMessage(tr("已取消修复“%1”").arg(label), true);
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
    updateRepairButton();
}

} // namespace t9
