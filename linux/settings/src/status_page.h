// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心“状态概览”页：展示环境、框架、运行状态、路径与版本，并提供显式操作。
// 安装级问题（启用方案、依赖、Onboard 布局）只提供“打开部署安装器”入口，不在本页承担安装生命周期。
#pragma once

#include <functional>

#include <QCoreApplication>
#include <QString>

#include <DPushButton>

#include "settings_page.h"
#include "settings_service.h"

namespace Dtk {
namespace Widget {
class DLabel;
class DSuggestButton;
} // namespace Widget
} // namespace Dtk

namespace t9 {

class StatusPage : public SettingsPage {
    Q_DECLARE_TR_FUNCTIONS(StatusPage)
public:
    explicit StatusPage(const XdgPaths &paths, bool offline, QWidget *parent = nullptr);

    void setEnvironment(const Environment &environment) override;
    void refresh() override;
    bool isOffline() const { return offline_; }

private:
    void runAction(const QString &pending, const std::function<OperationResult()> &operation);
    void showResult(const OperationResult &result);

    XdgPaths paths_;
    bool offline_ = false;
    bool busy_ = false;
    Environment environment_;

    Dtk::Widget::DLabel *offlineNote_ = nullptr;
    Dtk::Widget::DLabel *envHint_ = nullptr;

    Dtk::Widget::DLabel *systemValue_ = nullptr;
    Dtk::Widget::DLabel *frameworkValue_ = nullptr;
    Dtk::Widget::DLabel *runningValue_ = nullptr;
    Dtk::Widget::DLabel *userDirValue_ = nullptr;
    Dtk::Widget::DLabel *rimeValue_ = nullptr;
    Dtk::Widget::DLabel *onboardValue_ = nullptr;
    Dtk::Widget::DLabel *layoutValue_ = nullptr;
    Dtk::Widget::DLabel *schemeValue_ = nullptr;
    Dtk::Widget::DLabel *versionValue_ = nullptr;
    Dtk::Widget::DLabel *resultLabel_ = nullptr;

    Dtk::Widget::DPushButton *installBtn_ = nullptr;
    Dtk::Widget::DSuggestButton *deployBtn_ = nullptr;
    Dtk::Widget::DPushButton *reloadBtn_ = nullptr;
    Dtk::Widget::DPushButton *startFcitxBtn_ = nullptr;
    Dtk::Widget::DPushButton *onboardBtn_ = nullptr;
    Dtk::Widget::DPushButton *activateRimeBtn_ = nullptr;
    Dtk::Widget::DPushButton *onboardDefaultBtn_ = nullptr;
    Dtk::Widget::DPushButton *refreshBtn_ = nullptr;
};

} // namespace t9
