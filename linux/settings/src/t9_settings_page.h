// SPDX-License-Identifier: MIT
// T9 设置页：编辑 docs/rime-audit.md §5.7 定义的完整 T9 受管设置。
// 所有写入委托 SettingsService（公共核心库事务），仅写入用户 XDG 目录。
#pragma once

#include <QString>
#include <QWidget>

#include <array>

#include "settings_page.h"
#include "settings_store.h"
#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

class QGroupBox;
class QLabel;
class QPushButton;
class QRadioButton;
class QSpinBox;

namespace t9 {

class T9CheckBox;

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

    // 输入与候选
    T9CheckBox *learningBox_ = nullptr;
    T9CheckBox *combineBox_ = nullptr;
    T9CheckBox *spellingHintsBox_ = nullptr;
    T9CheckBox *completionBox_ = nullptr;
    QSpinBox *pageSizeSpin_ = nullptr;
    T9CheckBox *digitCodeBox_ = nullptr;

    // 表情与联想
    T9CheckBox *emojiBox_ = nullptr;
    T9CheckBox *kaomojiBox_ = nullptr;

    // 7 键与方向键
    QRadioButton *delimiterSeparatorRadio_ = nullptr;
    QRadioButton *delimiterFilterRadio_ = nullptr;
    QRadioButton *arrowCursorRadio_ = nullptr;
    QRadioButton *arrowPagingRadio_ = nullptr;

    // 模糊音与多一码
    T9CheckBox *duoyimaBox_ = nullptr;
    std::array<T9CheckBox *, kT9FuzzyRuleCount> fuzzyBoxes_{};

    // 应用行为
    T9CheckBox *deployBox_ = nullptr;
    T9CheckBox *reloadBox_ = nullptr;

    QGroupBox *inputGroup_ = nullptr;
    QGroupBox *expressionGroup_ = nullptr;
    QGroupBox *keysGroup_ = nullptr;
    QGroupBox *fuzzyGroup_ = nullptr;
    QGroupBox *behaviorGroup_ = nullptr;
    QPushButton *applyBtn_ = nullptr;
    QPushButton *resetBtn_ = nullptr;
    QPushButton *reloadBtn_ = nullptr;
    QLabel *pathLabel_ = nullptr;
    QLabel *managedKeysLabel_ = nullptr;
    QLabel *offlineNote_ = nullptr;
    QLabel *fileStatusLabel_ = nullptr;
    QLabel *hintLabel_ = nullptr;
    QLabel *resultLabel_ = nullptr;
};

} // namespace t9
