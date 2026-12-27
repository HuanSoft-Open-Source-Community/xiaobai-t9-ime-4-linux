// SPDX-License-Identifier: GPL-3.0-or-later
// T9 设置页：编辑 docs/rime-audit.md §5.7 定义的完整 T9 受管设置。
// 所有写入委托 SettingsService（公共核心库事务），仅写入用户 XDG 目录。
// 界面使用 DTK 原生控件（DSwitchButton / DRadioButton / DSpinBox / DFrame / DLabel），
// 状态文字与颜色由 DPalette / DFontSizeManager 统一提供，不自绘控件、不写 QSS。
#pragma once

#include <QString>
#include <QWidget>

#include <array>

#include <DPushButton>
#include <DRadioButton>
#include <DSwitchButton>

#include "settings_page.h"
#include "settings_store.h"
#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

namespace Dtk {
namespace Widget {
class DFrame;
class DLabel;
class DSpinBox;
} // namespace Widget
} // namespace Dtk

namespace t9 {

/// T9 设置页。构造后需由外壳调用 setEnvironment() 注入探测结果（页面据此定位用户 Rime 目录）；
/// 外壳在主窗口注册为 "t9" 页面，切换页面时调用 refresh()。
class T9SettingsPage : public SettingsPage
{
    Q_DECLARE_TR_FUNCTIONS(T9SettingsPage)

public:
    explicit T9SettingsPage(const XdgPaths &paths, bool offline, QWidget *parent = nullptr);

    /// 更新环境并重新读取设置（外壳刷新环境后调用）。
    void setEnvironment(const Environment &environment) override;
    /// 重新读取磁盘上的 T9 设置（外壳切换到本页时调用）。
    void refresh() override;

    /// 从磁盘重新读取设置并刷新界面。
    void loadFromDisk();

    /// 按当前界面控件值组装设置（不写入磁盘，不做归一化）。
    T9Settings settingsFromWidgets() const;

private:
    void setWidgets(const T9Settings &settings);
    void setFormEnabled(bool enabled);
    void updateSchemeFileStatus();
    void applySettings();
    void resetDefaults();
    void reload();
    void showResult(const QString &text, bool ok);

    XdgPaths paths_;
    Environment environment_;
    bool offline_ = false;
    /// 最近一次 loadFromDisk() 的真实结果（供 reload() 按实际结果提示）。
    bool lastLoadOk_ = true;
    QString lastLoadError_;

    // 输入与候选
    Dtk::Widget::DSwitchButton *learningBox_ = nullptr;
    Dtk::Widget::DSwitchButton *combineBox_ = nullptr;
    Dtk::Widget::DSwitchButton *spellingHintsBox_ = nullptr;
    Dtk::Widget::DSwitchButton *completionBox_ = nullptr;
    Dtk::Widget::DSpinBox *pageSizeSpin_ = nullptr;
    Dtk::Widget::DSwitchButton *digitCodeBox_ = nullptr;

    // 表情与联想
    Dtk::Widget::DSwitchButton *emojiBox_ = nullptr;
    Dtk::Widget::DSwitchButton *kaomojiBox_ = nullptr;

    // 7 键与方向键
    Dtk::Widget::DRadioButton *delimiterSeparatorRadio_ = nullptr;
    Dtk::Widget::DRadioButton *delimiterFilterRadio_ = nullptr;
    Dtk::Widget::DRadioButton *arrowCursorRadio_ = nullptr;
    Dtk::Widget::DRadioButton *arrowPagingRadio_ = nullptr;

    // 模糊音与多一码
    Dtk::Widget::DSwitchButton *duoyimaBox_ = nullptr;
    std::array<Dtk::Widget::DSwitchButton *, kT9FuzzyRuleCount> fuzzyBoxes_{};

    // 应用行为
    Dtk::Widget::DSwitchButton *deployBox_ = nullptr;
    Dtk::Widget::DSwitchButton *reloadBox_ = nullptr;

    Dtk::Widget::DFrame *inputGroup_ = nullptr;
    Dtk::Widget::DFrame *expressionGroup_ = nullptr;
    Dtk::Widget::DFrame *keysGroup_ = nullptr;
    Dtk::Widget::DFrame *fuzzyGroup_ = nullptr;
    Dtk::Widget::DFrame *behaviorGroup_ = nullptr;
    Dtk::Widget::DPushButton *applyBtn_ = nullptr;
    Dtk::Widget::DPushButton *resetBtn_ = nullptr;
    Dtk::Widget::DPushButton *reloadBtn_ = nullptr;
    Dtk::Widget::DLabel *pathLabel_ = nullptr;
    Dtk::Widget::DLabel *managedKeysLabel_ = nullptr;
    Dtk::Widget::DLabel *offlineNote_ = nullptr;
    Dtk::Widget::DLabel *fileStatusLabel_ = nullptr;
    Dtk::Widget::DLabel *hintLabel_ = nullptr;
    Dtk::Widget::DLabel *resultLabel_ = nullptr;
};

} // namespace t9
