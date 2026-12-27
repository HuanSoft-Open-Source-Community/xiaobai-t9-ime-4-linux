// SPDX-License-Identifier: GPL-3.0-or-later
// 控制中心“关于”页：展示版本、范围、许可证、项目链接与用户数据路径。
#pragma once

#include <QCoreApplication>
#include <QString>

#include "settings_page.h"

namespace Dtk {
namespace Widget {
class DCommandLinkButton;
class DLabel;
} // namespace Widget
} // namespace Dtk

namespace t9 {

class AboutPage : public SettingsPage {
    Q_DECLARE_TR_FUNCTIONS(AboutPage)
public:
    explicit AboutPage(const XdgPaths &paths, bool offline, QWidget *parent = nullptr);

    void setEnvironment(const Environment &environment) override;
    void refresh() override;
    bool isOffline() const { return offline_; }

    /// 项目链接（离线模式下链接按钮禁用，只读展示）。
    static QString homepageUrl();
    static QString upstreamUrl();

private:
    void openLink(const QString &url, const QString &title);

    XdgPaths paths_;
    bool offline_ = false;
    Environment environment_;

    Dtk::Widget::DLabel *versionLabel_ = nullptr;
    Dtk::Widget::DLabel *rimeDirValue_ = nullptr;
    Dtk::Widget::DLabel *onboardDirValue_ = nullptr;
    Dtk::Widget::DLabel *appIdValue_ = nullptr;
    Dtk::Widget::DCommandLinkButton *homepageButton_ = nullptr;
    Dtk::Widget::DCommandLinkButton *upstreamButton_ = nullptr;
};

} // namespace t9
