// SPDX-License-Identifier: MIT
// 小白 T9 一键部署安装工具 — 主窗口（DTK/Qt Widgets）
//
// 界面只负责展示与收集选项：环境检查、安装请求构建、事务安装/回滚与诊断格式化
// 全部复用 installer_core 与公共核心库 libt9linux。窗口本身不直接写任何文件。
//
// 兼容性：仅使用 Qt Widgets 与 Dtk::Widget::DMainWindow 公共 API（DTK5/Qt5 与
// DTK6/Qt6 通用）；不定义 Q_OBJECT，因此不依赖 moc，可在 AUTOMOC OFF 的构建中
// 直接编译（信号槽使用成员函数指针，不声明自定义信号）。

#pragma once

#include <QMainWindow>
#include <QString>

#include <DMainWindow>

#include "installer_core.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QTreeWidget;

namespace t9 {
namespace installer {

/// 主窗口启动参数（来自命令行与运行环境）。
struct InstallerWindowOptions {
    /// 显式方案源目录；为空时按候选路径自动查找。
    QString schemeDir;
    /// 显式 Onboard 布局资源目录；为空时按候选路径自动查找。
    QString resourcesDir;
    /// 程序所在目录（用于定位安装后的 share/t9linux 资源）；为空时取 applicationDirPath()。
    QString appDir;
    /// 用户请求的输入法框架：auto / fcitx5 / fcitx4。
    QString framework = QStringLiteral("auto");
    /// 是否探测输入法运行状态（测试可关闭以避免调用宿主 fcitx5-remote）。
    bool detectRunning = true;
    /// 初始页签：0=环境检查，1=安装选项，2=卸载/回滚，3=诊断与日志。
    int initialPage = 0;
};

/// 一键部署安装工具主窗口。
class InstallerWindow : public Dtk::Widget::DMainWindow {
public:
    explicit InstallerWindow(const InstallerWindowOptions &options, QWidget *parent = nullptr);
    ~InstallerWindow() override;

    /// 重新执行只读环境检查并刷新全部界面状态。
    void refreshDiagnostics();

    /// 切换页签（0..3）；越界返回 false。
    bool setPage(int page);
    int currentPage() const;

    /// 供离屏自检/测试读取的状态。
    bool hasBlocking() const;
    int diagnosticItemCount() const;
    QString selectedFrameworkId() const;
    bool installEnabled() const;
    QString lastMessage() const;
    int transactionCount() const;
    QString currentDiagnosticsText() const;

private:
    // 界面构建
    void buildUi();
    QWidget *createCheckPage();
    QWidget *createInstallPage();
    QWidget *createUninstallPage();
    QWidget *createDiagnosticsPage();

    // 状态刷新
    void applyDiagnostics(const DiagnosticsReport &report);
    void refreshTransactions(const DiagnosticsReport &report);
    void updateInstallAvailability();
    void updateUninstallAvailability();
    void appendLog(const QString &text);
    void updateDiagnosticsText();
    void setStatusMessage(const QString &text, bool error = false);
    void setBusy(bool busy);

    // 选项收集
    InstallOptions currentInstallOptions() const;
    FcitxFramework requestedFramework() const;
    DiagnosticsOptions currentDiagnosticsOptions() const;
    DiagnosticsReport runDiagnostics(bool *ok, QString *error = nullptr) const;

    // 交互动作
    void onRefreshClicked();
    void onInstallClicked();
    void onUninstallClicked();
    void onInstallDepsClicked();
    void onBrowseSchemeClicked();
    void onBrowseResourcesClicked();
    void onOpenSettingsClicked();
    void onCopyDiagnosticsClicked();
    void onSchemeEdited();
    void onResourcesEdited();
    void onFrameworkChanged();

    InstallerWindowOptions options_;
    DiagnosticsReport report_;
    bool reportValid_ = false;
    bool busy_ = false;
    bool onboardDesired_ = true;
    QString lastMessage_;
    QString logText_;

    QTabWidget *tabs_ = nullptr;

    // 环境检查页
    QTreeWidget *checkTree_ = nullptr;
    QLabel *checkSummary_ = nullptr;
    QLabel *checkConclusion_ = nullptr;
    QLabel *checkFramework_ = nullptr;
    QLabel *checkScheme_ = nullptr;
    QLabel *checkResources_ = nullptr;
    QLabel *checkDeps_ = nullptr;
    QPushButton *refreshButton_ = nullptr;

    // 安装选项页
    QComboBox *frameworkCombo_ = nullptr;
    QLineEdit *schemeEdit_ = nullptr;
    QLineEdit *resourcesEdit_ = nullptr;
    QCheckBox *enableSchemaCheck_ = nullptr;
    QCheckBox *configureFcitxCheck_ = nullptr;
    QCheckBox *deployCheck_ = nullptr;
    QCheckBox *reloadCheck_ = nullptr;
    QCheckBox *onboardCheck_ = nullptr;
    QCheckBox *forceCheck_ = nullptr;
    QLabel *installTargets_ = nullptr;
    QLabel *installHint_ = nullptr;
    QPushButton *installButton_ = nullptr;
    QPushButton *installDepsButton_ = nullptr;

    // 卸载/回滚页
    QTreeWidget *transactionTree_ = nullptr;
    QLabel *uninstallHint_ = nullptr;
    QPushButton *uninstallButton_ = nullptr;

    // 诊断与日志页
    QPlainTextEdit *diagnosticsText_ = nullptr;
    QPushButton *copyDiagnosticsButton_ = nullptr;

    // 底部状态栏
    QLabel *statusLabel_ = nullptr;
    QPushButton *openSettingsButton_ = nullptr;
};

} // namespace installer
} // namespace t9
