// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心“诊断与修复”页：DTK 原生列表展示检查结果，修复动作需经用户确认。
#pragma once

#include <functional>

#include <QCoreApplication>
#include <QString>

#include <DPushButton>

#include "diagnostics.h"
#include "settings_page.h"

class QEvent;
class QObject;

namespace Dtk {
namespace Widget {
class DLabel;
class DListView;
class DSuggestButton;
} // namespace Widget
} // namespace Dtk

namespace t9 {

class DiagnosePage : public SettingsPage {
    Q_DECLARE_TR_FUNCTIONS(DiagnosePage)
public:
    /// 二次确认回调：返回 true 表示用户确认执行。缺省使用 DTK 原生 DDialog；
    /// 测试/集成方可用 setConfirmHandler 覆盖交互，确认与取消都必须走同一路径。
    using ConfirmHandler = std::function<bool(const QString &title, const QString &message,
                                              const QString &confirmText)>;

    explicit DiagnosePage(const XdgPaths &paths, bool offline, QWidget *parent = nullptr);

    void setEnvironment(const Environment &environment) override;
    void refresh() override;
    bool isOffline() const { return offline_; }

    void setConfirmHandler(ConfirmHandler handler) { confirmHandler_ = std::move(handler); }

    /// 当前选中项对应的修复动作（无选中或无动作时为空）。
    QString selectedRepairAction() const;
    /// 全部异常项对应的去重修复动作（按安全执行顺序）。
    QStringList pendingRepairActions() const;
    /// 最近一次只读诊断的报表（只读访问）。
    const DiagnosticReport &report() const { return report_; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void syncListItemSize();
    void updateDetail(int row);
    void updateRepairButtons();
    void runSelectedRepair();
    void runAllRepairs();
    bool confirmRepair(const QString &checkTitle, const QString &actionLabel, const QString &detail);
    bool confirmRepairAll(const QStringList &actions);

    XdgPaths paths_;
    bool offline_ = false;
    Environment environment_;
    DiagnosticReport report_;

    Dtk::Widget::DLabel *summaryLabel_ = nullptr;
    Dtk::Widget::DListView *list_ = nullptr;
    Dtk::Widget::DLabel *detailMeta_ = nullptr;
    Dtk::Widget::DLabel *detailTitle_ = nullptr;
    Dtk::Widget::DLabel *detailText_ = nullptr;
    Dtk::Widget::DLabel *actionLabel_ = nullptr;
    Dtk::Widget::DLabel *resultLabel_ = nullptr;
    Dtk::Widget::DPushButton *recheckBtn_ = nullptr;
    Dtk::Widget::DPushButton *repairBtn_ = nullptr;
    Dtk::Widget::DSuggestButton *repairAllBtn_ = nullptr;

    ConfirmHandler confirmHandler_;
};

} // namespace t9
