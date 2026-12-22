// SPDX-License-Identifier: MIT
// 控制中心主窗口实现。
#include "mainwindow.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <DTitlebar>

#include "pages.h"
#include "t9linux/environment.h"

namespace t9 {
namespace {

constexpr int kPageStatus = 0;
constexpr int kPageT9 = 1;
constexpr int kPageDiagnose = 2;
constexpr int kPageAbout = 3;

QStringList pageNames()
{
    return QStringList{QStringLiteral("status"), QStringLiteral("t9"),
                       QStringLiteral("diagnose"), QStringLiteral("about")};
}

QScrollArea *wrapInScroll(QWidget *page)
{
    auto *area = new QScrollArea;
    area->setWidget(page);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    return area;
}

} // namespace

SettingsWindow::SettingsWindow(const XdgPaths &paths, const QProcessEnvironment &processEnvironment,
                               bool offline, QWidget *parent)
    : Dtk::Widget::DMainWindow(parent),
      paths_(paths),
      processEnv_(processEnvironment),
      offline_(offline)
{
    setWindowTitle(QStringLiteral("小白 T9 控制中心"));
    resize(1000, 780);
    setMinimumSize(860, 600);
    if (titlebar()) {
        titlebar()->setTitle(QStringLiteral("小白 T9 控制中心"));
        titlebar()->setIcon(QIcon::fromTheme(QStringLiteral("input-keyboard")));
    }

    // 首次探测：用于“关于”页展示；页面随后通过 applyEnvironment() 获得同一份结果。
    ProbeOptions options;
    options.environment = processEnv_;
    options.detectRunning = !offline_;
    environment_ = EnvironmentProbe::detect(options);

    auto *central = new QWidget(this);
    setCentralWidget(central);
    auto *outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    nav_ = new QListWidget;
    nav_->setFixedWidth(168);
    nav_->setFrameShape(QFrame::NoFrame);
    nav_->setSpacing(2);
    nav_->setStyleSheet(QStringLiteral(
        "QListWidget { padding: 10px 6px; }"
        "QListWidget::item { padding: 10px 12px; border-radius: 6px; }"
        "QListWidget::item:selected, QListWidget::item:selected:!active {"
        "  background: #2f6fed; color: #ffffff; }"));
    nav_->addItems(QStringList{QStringLiteral("状态概览"), QStringLiteral("T9 设置"),
                               QStringLiteral("诊断与修复"), QStringLiteral("关于")});
    body->addWidget(nav_);

    stack_ = new QStackedWidget;
    statusPage_ = new StatusPage(paths_, offline_);
    t9Page_ = new T9SettingsPage(paths_, offline_);
    diagnosePage_ = new DiagnosePage(paths_, offline_);

    stack_->addWidget(wrapInScroll(statusPage_));
    stack_->addWidget(wrapInScroll(t9Page_));
    stack_->addWidget(diagnosePage_);
    stack_->addWidget(wrapInScroll(createAboutPage(paths_, environment_)));
    body->addWidget(stack_, 1);
    outer->addLayout(body, 1);

    footer_ = new QLabel(QStringLiteral("就绪：所有设置仅写入用户 XDG 目录；不修改系统文件。"));
    footer_->setWordWrap(true);
    footer_->setContentsMargins(16, 8, 16, 8);
    footer_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    outer->addWidget(footer_);

    statusPage_->onMessage = [this](const QString &text, bool ok) { setStatus(text, ok); };
    statusPage_->onEnvironmentChanged = [this]() { refreshEnvironment(); };
    t9Page_->onMessage = [this](const QString &text, bool ok) { setStatus(text, ok); };
    t9Page_->onEnvironmentChanged = [this]() { refreshEnvironment(); };
    diagnosePage_->onMessage = [this](const QString &text, bool ok) { setStatus(text, ok); };
    diagnosePage_->onEnvironmentChanged = [this]() { refreshEnvironment(); };

    connect(nav_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= stack_->count())
            return;
        stack_->setCurrentIndex(row);
        refreshPage(row);
    });

    applyEnvironment();
    nav_->setCurrentRow(kPageStatus);
    stack_->setCurrentIndex(kPageStatus);
}

void SettingsWindow::applyEnvironment()
{
    statusPage_->setEnvironment(environment_);
    t9Page_->setEnvironment(environment_);
    diagnosePage_->setEnvironment(environment_);
}

void SettingsWindow::refreshEnvironment()
{
    ProbeOptions options;
    options.environment = processEnv_;
    options.detectRunning = !offline_;
    environment_ = EnvironmentProbe::detect(options);
    applyEnvironment();
}

bool SettingsWindow::selectPage(const QString &name)
{
    const int index = pageNames().indexOf(name);
    if (index < 0)
        return false;
    if (nav_->currentRow() == index) {
        stack_->setCurrentIndex(index);
        refreshPage(index);
    } else {
        nav_->setCurrentRow(index);
    }
    return true;
}

QString SettingsWindow::currentPageName() const
{
    const int index = nav_->currentRow();
    const QStringList names = pageNames();
    return index >= 0 && index < names.size() ? names.at(index) : QString();
}

void SettingsWindow::refreshPage(int index)
{
    switch (index) {
    case kPageStatus:
        statusPage_->refresh();
        break;
    case kPageT9:
        t9Page_->loadFromDisk();
        break;
    case kPageDiagnose:
        diagnosePage_->refresh();
        break;
    case kPageAbout:
        break;
    default:
        break;
    }
}

void SettingsWindow::setStatus(const QString &text, bool ok)
{
    footer_->setText(text);
    footer_->setAccessibleDescription(ok ? QStringLiteral("成功或提示") : QStringLiteral("失败"));
}

} // namespace t9
