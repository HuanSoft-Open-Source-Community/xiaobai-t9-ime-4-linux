// SPDX-License-Identifier: MIT
// 小白 T9 控制中心主窗口：左侧导航 + 页面栈 + 底部状态栏。
#pragma once

#include <QMainWindow>
#include <QProcessEnvironment>
#include <QString>

#include <DMainWindow>

#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

class QLabel;
class QListWidget;
class QStackedWidget;

namespace t9 {

class StatusPage;
class T9SettingsPage;
class DiagnosePage;

class SettingsWindow : public Dtk::Widget::DMainWindow {
public:
    SettingsWindow(const XdgPaths &paths, const QProcessEnvironment &processEnvironment,
                   bool offline, QWidget *parent = nullptr);

    /// 切换到指定页面：status / t9 / diagnose / about；未知名称返回 false。
    bool selectPage(const QString &name);
    QString currentPageName() const;

    /// 重新探测环境并刷新所有动态页面（仍遵守 offline 设置）。
    void refreshEnvironment();

private:
    void applyEnvironment();
    void refreshPage(int index);
    void setStatus(const QString &text, bool ok);

    XdgPaths paths_;
    QProcessEnvironment processEnv_;
    bool offline_ = false;
    Environment environment_;

    QListWidget *nav_ = nullptr;
    QStackedWidget *stack_ = nullptr;
    QLabel *footer_ = nullptr;
    StatusPage *statusPage_ = nullptr;
    T9SettingsPage *t9Page_ = nullptr;
    DiagnosePage *diagnosePage_ = nullptr;
};

} // namespace t9
