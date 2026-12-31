// SPDX-License-Identifier: GPL-3.0-or-later
// 快捷短语页：迁移自早期独立快捷短语面板，提供 9 个槽位（编码 7661–7669）编辑，
// 写入用户 Rime 词库 dicts/xiaobai_quick_phrase.dict.yaml 并复用 SettingsService 部署/重载。
#pragma once

#include <array>

#include <QString>
#include <QWidget>

#include <DPushButton>

#include "quick_phrase_store.h"
#include "settings_page.h"
#include "t9linux/environment.h"
#include "t9linux/xdg_paths.h"

class QEvent;
class QGraphicsOpacityEffect;
class QParallelAnimationGroup;
class QPropertyAnimation;

namespace Dtk {
namespace Widget {
class DFrame;
class DIconButton;
class DLabel;
class DLineEdit;
class DSuggestButton;
} // namespace Widget
} // namespace Dtk

namespace t9 {

class QuickPhrasePage : public SettingsPage {
    Q_DECLARE_TR_FUNCTIONS(QuickPhrasePage)

public:
    explicit QuickPhrasePage(const XdgPaths &paths, bool offline, QWidget *parent = nullptr);

    void setEnvironment(const Environment &environment) override;
    void refresh() override;

    bool isOffline() const { return offline_; }
    /// 按当前界面控件值组装 9 条短语（不写入磁盘）。
    QuickPhrases phrasesFromWidgets() const;

protected:
    void changeEvent(QEvent *event) override;

private:
    struct ClearButtonState {
        Dtk::Widget::DIconButton *button = nullptr;
        QGraphicsOpacityEffect *effect = nullptr;
        QParallelAnimationGroup *animation = nullptr;
        QPropertyAnimation *widthAnimation = nullptr;
        QPropertyAnimation *opacityAnimation = nullptr;
        int fullWidth = 0;
    };

    void setWidgets(const QuickPhrases &phrases);
    void updateClearButton(int slot, bool animated);
    void updateActionStates();
    void loadFromDisk();
    void savePhrases();
    void reload();
    void showResult(const QString &text, bool ok);

    XdgPaths paths_;
    Environment environment_;
    bool offline_ = false;
    bool loadOk_ = true;
    QString loadError_;
    bool updatingWidgets_ = false;

    Dtk::Widget::DFrame *panel_ = nullptr;
    std::array<Dtk::Widget::DLineEdit *, kQuickPhraseSlotCount> edits_{};
    std::array<ClearButtonState, kQuickPhraseSlotCount> clearStates_{};
    Dtk::Widget::DPushButton *reloadBtn_ = nullptr;
    Dtk::Widget::DSuggestButton *saveBtn_ = nullptr;
    Dtk::Widget::DLabel *pathLabel_ = nullptr;
    Dtk::Widget::DLabel *hintLabel_ = nullptr;
    Dtk::Widget::DLabel *resultLabel_ = nullptr;
};

} // namespace t9
