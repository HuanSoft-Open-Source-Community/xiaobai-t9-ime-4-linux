// SPDX-License-Identifier: MIT
// 控制中心页面：状态概览、T9 设置、诊断与修复、关于。
#pragma once

#include <functional>

#include <QString>
#include <QStringList>
#include <QWidget>

#include "diagnostics.h"
#include "settings_service.h"
#include "settings_store.h"
#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

class QCheckBox;
class QGroupBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;

namespace t9 {

/// 页脚消息回调：text 为面向用户的中文消息，ok 为成功/失败/提示。
using MessageHandler = std::function<void(const QString &text, bool ok)>;

/// 状态概览页：只读展示环境与 T9 资源状态，提供启用方案、部署、重载、启动等显式操作。
class StatusPage : public QWidget {
public:
    StatusPage(const XdgPaths &paths, bool offline, QWidget *parent = nullptr);

    void setEnvironment(const Environment &environment);
    void refresh();

    MessageHandler onMessage;
    std::function<void()> onEnvironmentChanged;

private:
    void runAction(const QString &pending, const std::function<OperationResult()> &operation);
    void showResult(const OperationResult &result);

    XdgPaths paths_;
    Environment environment_;
    bool offline_ = false;

    QLabel *envHint_ = nullptr;
    QLabel *offlineNote_ = nullptr;
    QLabel *systemValue_ = nullptr;
    QLabel *frameworkValue_ = nullptr;
    QLabel *runningValue_ = nullptr;
    QLabel *userDirValue_ = nullptr;
    QLabel *rimeValue_ = nullptr;
    QLabel *onboardValue_ = nullptr;
    QLabel *layoutValue_ = nullptr;
    QLabel *schemeValue_ = nullptr;
    QLabel *versionValue_ = nullptr;
    QLabel *resultLabel_ = nullptr;

    QPushButton *enableBtn_ = nullptr;
    QPushButton *deployBtn_ = nullptr;
    QPushButton *reloadBtn_ = nullptr;
    QPushButton *startFcitxBtn_ = nullptr;
    QPushButton *onboardBtn_ = nullptr;
    QPushButton *activateRimeBtn_ = nullptr;
    QPushButton *onboardDefaultBtn_ = nullptr;
    QPushButton *refreshBtn_ = nullptr;
};

/// T9 设置页：编辑首版 6 项受管设置；写入用户 Rime 目录并可选部署/重载。
class T9SettingsPage : public QWidget {
public:
    T9SettingsPage(const XdgPaths &paths, bool offline, QWidget *parent = nullptr);

    void setEnvironment(const Environment &environment);
    void loadFromDisk();

    MessageHandler onMessage;
    std::function<void()> onEnvironmentChanged;

private:
    T9Settings settingsFromWidgets() const;
    void setWidgets(const T9Settings &settings);
    void setFormEnabled(bool enabled);
    void applySettings();
    void resetDefaults();
    void reload();
    void showResult(const QString &text, bool ok);

    XdgPaths paths_;
    Environment environment_;
    bool offline_ = false;

    QCheckBox *learningBox_ = nullptr;
    QCheckBox *combineBox_ = nullptr;
    QCheckBox *spellingHintsBox_ = nullptr;
    QCheckBox *completionBox_ = nullptr;
    QSpinBox *pageSizeSpin_ = nullptr;
    QCheckBox *digitCodeBox_ = nullptr;
    QCheckBox *deployBox_ = nullptr;
    QCheckBox *reloadBox_ = nullptr;
    QGroupBox *inputGroup_ = nullptr;
    QGroupBox *behaviorGroup_ = nullptr;
    QPushButton *applyBtn_ = nullptr;
    QPushButton *resetBtn_ = nullptr;
    QPushButton *reloadBtn_ = nullptr;
    QLabel *pathLabel_ = nullptr;
    QLabel *offlineNote_ = nullptr;
    QLabel *hintLabel_ = nullptr;
    QLabel *resultLabel_ = nullptr;
};

/// 诊断与修复页：展示 Diagnostics 报告；所选修复仅在显式点击后执行。
class DiagnosePage : public QWidget {
public:
    DiagnosePage(const XdgPaths &paths, bool offline, QWidget *parent = nullptr);

    void setEnvironment(const Environment &environment);
    void refresh();

    MessageHandler onMessage;
    std::function<void()> onEnvironmentChanged;

private:
    void runSelectedRepair();
    void updateDetail(QTreeWidgetItem *item);
    void updateRepairButton();

    XdgPaths paths_;
    Environment environment_;
    bool offline_ = false;
    DiagnosticReport report_;

    QLabel *summaryLabel_ = nullptr;
    QLabel *detailLabel_ = nullptr;
    QLabel *resultLabel_ = nullptr;
    QTreeWidget *tree_ = nullptr;
    QPushButton *recheckBtn_ = nullptr;
    QPushButton *repairBtn_ = nullptr;
};

/// 关于页：版本、首版范围与工具重构对照。
QWidget *createAboutPage(const XdgPaths &paths, const Environment &environment, QWidget *parent = nullptr);

} // namespace t9
