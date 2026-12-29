// SPDX-License-Identifier: GPL-3.0-or-later
// 小白 T9 一键部署安装工具 — 主窗口（DTK/Qt Widgets）
//
// 界面只负责展示与收集选项：环境检查、安装请求构建、事务安装/回滚与诊断格式化
// 全部复用 installer_core 与公共核心库 libt9linux。窗口本身不直接写任何文件。
//
// 兼容性：仅使用 Qt Widgets 与 DTK Widget 公开 API（DTK5/Qt5 与 DTK6/Qt6 通用）。
// 不定义 Q_OBJECT（沿用不启用 moc 的构建约定），翻译上下文由
// Q_DECLARE_TR_FUNCTIONS(InstallerWindow) 显式指定为 InstallerWindow。
#pragma once

#include <QCoreApplication>
#include <QMainWindow>
#include <QString>

#include <DMainWindow>

#include "installer_core.h"

class QPushButton;
class QStandardItemModel;
class QStackedWidget;
class QVBoxLayout;

namespace Dtk {
namespace Widget {
class DCommandLinkButton;
class DComboBox;
class DDrawer;
class DLabel;
class DLineEdit;
class DListView;
class DSuggestButton;
class DSwitchButton;
class DTabBar;
class DTextEdit;
class DWarningButton;
} // namespace Widget
} // namespace Dtk

namespace t9 {
namespace installer {

// 安装器窗口的可配置项（全部来自命令行或环境变量，不落盘）。
struct InstallerWindowOptions {
    QString schemeDir;      // 显式方案源目录；为空时自动查找
    QString resourcesDir;   // 显式 Onboard 布局资源目录；为空时自动查找
    QString appDir;         // 应用所在目录，用于定位同目录的 t9-settings
    QString framework;      // auto / fcitx5 / fcitx4
    bool detectRunning = true; // 是否检测运行中的 fcitx 进程
    int initialPage = 0;    // 初始页面（0..3）
};

// 主窗口：只保留安装生命周期（环境预检、安装/升级/修复、卸载回滚、诊断）。
// T9 行为设置、皮肤设置、运行期切换等由控制中心负责，通过“打开控制中心”移交。
class InstallerWindow : public Dtk::Widget::DMainWindow {
    Q_DECLARE_TR_FUNCTIONS(InstallerWindow)

public:
    explicit InstallerWindow(const InstallerWindowOptions &options);

    // 重新执行环境检查并刷新界面。
    void refreshDiagnostics();

    // 切换页面；页码越界返回 false 且不改变当前页。
    bool setPage(int index);

    // 当前页面（0..3）。
    int currentPage() const;

    // 环境检查结果是否包含阻塞项。
    bool hasBlocking() const;

    // 环境检查列表中展示的条目数。
    int diagnosticItemCount() const;

    // 当前选定（或自动检测到）的输入法框架 ID。
    QString selectedFrameworkId() const;

    // “开始安装”按钮当前是否可用。
    bool installEnabled() const;

    // 最近一次状态栏消息。
    QString lastMessage() const;

    // “卸载与回滚”页的事务条目数。
    int transactionCount() const;

    // “诊断日志”页当前展示的纯文本内容。
    QString currentDiagnosticsText() const;

private:
    void buildUi();
    QWidget *createCheckPage();
    QWidget *createInstallPage();
    QWidget *createUninstallPage();
    QWidget *createDiagnosticsPage();
    void addPageHeading(QVBoxLayout *layout, const QString &title, const QString &description);
    QString installTargetsText(const DiagnosticsReport &report) const;
    QString installSummaryText(const InstallOptions &options, const DiagnosticsReport &report) const;
    void updateInstallSummary();
    void applyDiagnostics(const DiagnosticsReport &report);
    void refreshTransactions(const DiagnosticsReport &report);
    void updateInstallAvailability();
    void updateUninstallAvailability();
    void appendLog(const QString &text);
    void updateDiagnosticsText();
    void setStatusMessage(const QString &text, bool error = false);
    void setBusy(bool busy);

    DiagnosticsOptions currentDiagnosticsOptions() const;
    InstallOptions currentInstallOptions() const;
    FcitxFramework requestedFramework() const;
    bool runDiagnostics(DiagnosticsReport *report, QString *error) const;

    void onRefreshClicked();
    void onInstallClicked();
    void onUninstallClicked();
    void onInstallDepsClicked();
    void onBrowseSchemeClicked();
    void onBrowseResourcesClicked();
    void onOpenSettingsClicked();
    void onCopyDiagnosticsClicked();
    void onSchemeEdited(const QString &text);
    void onResourcesEdited(const QString &text);
    void onFrameworkChanged();

    InstallerWindowOptions options_;
    DiagnosticsReport report_;
    bool reportValid_ = false;
    bool busy_ = false;
    bool onboardDesired_ = true; // 用户是否希望安装 Onboard 布局（资源有效时默认勾选）
    QString lastMessage_;
    QString logText_;

    // 导航与页面容器
    Dtk::Widget::DTabBar *tabBar_ = nullptr;
    QStackedWidget *stack_ = nullptr;

    // 环境检查页
    Dtk::Widget::DLabel *checkIcon_ = nullptr;
    Dtk::Widget::DLabel *checkConclusion_ = nullptr;
    Dtk::Widget::DListView *checkList_ = nullptr;
    QStandardItemModel *checkModel_ = nullptr;
    Dtk::Widget::DLabel *checkSummary_ = nullptr;
    Dtk::Widget::DLabel *checkSuggestion_ = nullptr;
    QPushButton *installDepsButton_ = nullptr;
    QPushButton *refreshButton_ = nullptr;
    Dtk::Widget::DSuggestButton *proceedButton_ = nullptr;

    // 安装页
    Dtk::Widget::DComboBox *frameworkCombo_ = nullptr;
    Dtk::Widget::DLabel *installSummary_ = nullptr;
    Dtk::Widget::DLabel *installTargets_ = nullptr;
    Dtk::Widget::DLabel *installHint_ = nullptr;
    Dtk::Widget::DDrawer *advancedDrawer_ = nullptr;
    Dtk::Widget::DCommandLinkButton *advancedHeaderButton_ = nullptr;
    Dtk::Widget::DLineEdit *schemeEdit_ = nullptr;
    Dtk::Widget::DLineEdit *resourcesEdit_ = nullptr;
    QPushButton *browseSchemeButton_ = nullptr;
    QPushButton *browseResourcesButton_ = nullptr;
    // 高级选项使用 DSwitchButton 开关：DCheckBox 在部分 DTK 主题（Chameleon）下勾选指示器不可见。
    Dtk::Widget::DSwitchButton *enableSchemaCheck_ = nullptr;
    Dtk::Widget::DSwitchButton *configureFcitxCheck_ = nullptr;
    Dtk::Widget::DSwitchButton *deployCheck_ = nullptr;
    Dtk::Widget::DSwitchButton *reloadCheck_ = nullptr;
    Dtk::Widget::DSwitchButton *onboardCheck_ = nullptr;
    Dtk::Widget::DSwitchButton *forceCheck_ = nullptr;
    Dtk::Widget::DLabel *onboardCheckLabel_ = nullptr;
    Dtk::Widget::DSuggestButton *installButton_ = nullptr;

    // 卸载与回滚页
    Dtk::Widget::DListView *transactionList_ = nullptr;
    QStandardItemModel *transactionModel_ = nullptr;
    Dtk::Widget::DLabel *transactionEmpty_ = nullptr;
    Dtk::Widget::DLabel *uninstallHint_ = nullptr;
    Dtk::Widget::DWarningButton *uninstallButton_ = nullptr;

    // 诊断日志页
    Dtk::Widget::DTextEdit *diagnosticsText_ = nullptr;
    QPushButton *copyDiagnosticsButton_ = nullptr;

    // 底部状态栏
    Dtk::Widget::DLabel *statusLabel_ = nullptr;
    QPushButton *openSettingsButton_ = nullptr;
};

} // namespace installer
} // namespace t9
