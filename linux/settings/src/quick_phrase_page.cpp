// SPDX-License-Identifier: GPL-3.0-or-later
#include "quick_phrase_page.h"

#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>

#include <DFontSizeManager>
#include <DFrame>
#include <DLabel>
#include <DLineEdit>
#include <DPalette>
#include <DSuggestButton>

#include "settings_service.h"

using namespace Dtk::Widget;

namespace t9 {
namespace {

Dtk::Widget::DLabel *makeTitle(const QString &text)
{
    auto *label = new Dtk::Widget::DLabel(text);
    label->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T4, QFont::DemiBold);
    label->setTextFormat(Qt::PlainText);
    return label;
}

Dtk::Widget::DLabel *makeBody(const QString &text)
{
    auto *label = new Dtk::Widget::DLabel(text);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

Dtk::Widget::DLabel *makeMuted(const QString &text)
{
    Dtk::Widget::DLabel *label = makeBody(text);
    label->setForegroundRole(DPalette::TextTips);
    return label;
}

Dtk::Widget::DLabel *makeWarning(const QString &text)
{
    Dtk::Widget::DLabel *label = makeBody(text);
    label->setForegroundRole(DPalette::TextWarning);
    return label;
}

QString resultText(const QString &title, bool ok, const QString &detail, const QStringList &warnings)
{
    QString text = (ok ? QuickPhrasePage::tr("成功：%1") : QuickPhrasePage::tr("失败：%1")).arg(title);
    if (!detail.isEmpty()) {
        text += QuickPhrasePage::tr("（%1）").arg(detail);
    }
    for (const QString &warning : warnings) {
        if (!warning.isEmpty()) {
            text += QLatin1Char('\n') + QuickPhrasePage::tr("提示：%1").arg(warning);
        }
    }
    return text;
}

} // namespace

QuickPhrasePage::QuickPhrasePage(const XdgPaths &paths, bool offline, QWidget *parent)
    : SettingsPage(parent), paths_(paths), offline_(offline)
{
    setObjectName(QStringLiteral("quickPhrasePage"));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(10);

    auto *header = new QHBoxLayout;
    header->setSpacing(8);
    header->addWidget(makeTitle(tr("快捷短语")));
    header->addStretch(1);
    reloadBtn_ = new Dtk::Widget::DPushButton(tr("重新读取"), this);
    reloadBtn_->setObjectName(QStringLiteral("quickPhraseReloadButton"));
    saveBtn_ = new Dtk::Widget::DSuggestButton(tr("保存并部署"), this);
    saveBtn_->setObjectName(QStringLiteral("quickPhraseSaveButton"));
    registerBusyButton(reloadBtn_);
    registerBusyButton(saveBtn_);
    header->addWidget(reloadBtn_);
    header->addWidget(saveBtn_);
    root->addLayout(header);

    auto *description = makeMuted(tr(
        "配置 9 条快捷短语（输入 7661–7669 触发）。保存后写入用户 Rime 词库并自动重新部署。"));
    description->setObjectName(QStringLiteral("quickPhraseDescription"));
    root->addWidget(description);

    pathLabel_ = makeMuted(QString());
    pathLabel_->setObjectName(QStringLiteral("quickPhrasePathLabel"));
    pathLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(pathLabel_);

    hintLabel_ = makeWarning(QString());
    hintLabel_->setObjectName(QStringLiteral("quickPhraseHintLabel"));
    hintLabel_->setVisible(false);
    root->addWidget(hintLabel_);

    resultLabel_ = makeBody(QString());
    resultLabel_->setObjectName(QStringLiteral("quickPhraseResultLabel"));
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);

    panel_ = new Dtk::Widget::DFrame(this);
    panel_->setObjectName(QStringLiteral("quickPhrasePanel"));
    panel_->setFrameRounded(true);
    panel_->setBackgroundRole(DPalette::ItemBackground);
    auto *panelLayout = new QVBoxLayout(panel_);
    panelLayout->setContentsMargins(16, 12, 16, 12);
    panelLayout->setSpacing(8);

    auto *panelTitle = new Dtk::Widget::DLabel(tr("短语列表"), panel_);
    panelTitle->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(panelTitle, DFontSizeManager::T6, QFont::DemiBold);
    panelTitle->setTextFormat(Qt::PlainText);
    panelLayout->addWidget(panelTitle);

    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(8);
    grid->setColumnStretch(1, 1);
    for (int i = 0; i < kQuickPhraseSlotCount; ++i) {
        auto *label = new Dtk::Widget::DLabel(tr("（%1）").arg(i + 1), panel_);
        label->setTextFormat(Qt::PlainText);
        DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
        auto *edit = new Dtk::Widget::DLineEdit(panel_);
        edit->setObjectName(QStringLiteral("quickPhraseEdit%1").arg(i + 1));
        edit->setPlaceholderText(tr("留空表示停用该槽位"));
        edit->setClearButtonEnabled(true);
        edit->setAccessibleName(tr("快捷短语 %1").arg(i + 1));
        edit->setToolTip(tr("输入编码 766%1，保存后重新部署 Rime 生效").arg(i + 1));
        connect(edit, &DLineEdit::textChanged, edit, [edit](const QString &) {
            if (edit->isAlert()) {
                edit->setAlert(false);
            }
        });
        edits_[static_cast<size_t>(i)] = edit;
        grid->addWidget(label, i, 0);
        grid->addWidget(edit, i, 1);
    }
    panelLayout->addLayout(grid);
    root->addWidget(panel_);
    root->addStretch(1);

    connect(reloadBtn_, &QPushButton::clicked, this, [this]() { reload(); });
    connect(saveBtn_, &QPushButton::clicked, this, [this]() { savePhrases(); });

    loadFromDisk();
}

void QuickPhrasePage::setEnvironment(const Environment &environment)
{
    environment_ = environment;
    loadFromDisk();
}

void QuickPhrasePage::refresh()
{
    loadFromDisk();
}

QuickPhrases QuickPhrasePage::phrasesFromWidgets() const
{
    QuickPhrases phrases;
    for (int i = 0; i < kQuickPhraseSlotCount; ++i) {
        DLineEdit *edit = edits_.at(static_cast<size_t>(i));
        phrases.entries[static_cast<size_t>(i)] = edit ? edit->text() : QString();
    }
    return phrases;
}

void QuickPhrasePage::setWidgets(const QuickPhrases &phrases)
{
    for (int i = 0; i < kQuickPhraseSlotCount; ++i) {
        DLineEdit *edit = edits_.at(static_cast<size_t>(i));
        if (edit) {
            edit->setAlert(false);
            edit->setText(phrases.entries.at(static_cast<size_t>(i)));
        }
    }
}

void QuickPhrasePage::updateActionStates()
{
    const bool frameworkKnown = environment_.activeFramework != FcitxFramework::Unknown;
    const bool editable = frameworkKnown && loadOk_ && !offline_;
    if (panel_) {
        panel_->setEnabled(editable);
    }
    if (saveBtn_) {
        saveBtn_->setEnabled(editable);
    }
    if (reloadBtn_) {
        reloadBtn_->setEnabled(true);
    }
}

void QuickPhrasePage::loadFromDisk()
{
    loadOk_ = true;
    loadError_.clear();
    if (environment_.activeFramework == FcitxFramework::Unknown) {
        loadOk_ = false;
        loadError_ = tr("未识别到受支持的输入法框架（fcitx4 / fcitx5）");
        setWidgets(QuickPhrases());
        pathLabel_->setText(QString());
        pathLabel_->setToolTip(QString());
        hintLabel_->setText(tr("未识别输入法框架，请安装并启用 fcitx5-rime 或 fcitx-rime。"));
        hintLabel_->setVisible(true);
        updateActionStates();
        return;
    }

    QuickPhraseStore store(paths_, environment_.activeFramework);
    const QuickPhraseLoadResult loaded = store.load();
    if (loaded.path.isEmpty()) {
        pathLabel_->setText(QString());
        pathLabel_->setToolTip(QString());
    } else if (loaded.exists) {
        pathLabel_->setText(tr("词库文件：%1").arg(loaded.path));
        pathLabel_->setToolTip(loaded.path);
    } else {
        pathLabel_->setText(tr("词库文件尚未创建：%1（保存时自动创建）").arg(loaded.path));
        pathLabel_->setToolTip(loaded.path);
    }
    if (!loaded.ok) {
        loadOk_ = false;
        loadError_ = loaded.error;
        setWidgets(QuickPhrases());
        hintLabel_->setText(loaded.error);
        hintLabel_->setVisible(true);
        updateActionStates();
        return;
    }
    hintLabel_->setText(QString());
    hintLabel_->setVisible(false);
    setWidgets(loaded.phrases);
    updateActionStates();
}

void QuickPhrasePage::savePhrases()
{
    if (offline_ || isBusy() || !loadOk_) {
        return;
    }
    if (environment_.activeFramework == FcitxFramework::Unknown) {
        showResult(tr("失败：未识别输入法框架，无法写入快捷短语。"), false);
        return;
    }

    QuickPhrases normalized;
    QString normalizeError;
    if (!QuickPhraseStore::normalize(phrasesFromWidgets(), &normalized, &normalizeError)) {
        for (int i = 0; i < kQuickPhraseSlotCount; ++i) {
            DLineEdit *edit = edits_.at(static_cast<size_t>(i));
            if (!edit) {
                continue;
            }
            const QString text = edit->text().trimmed();
            bool badControl = false;
            for (const QChar ch : text) {
                if (ch.unicode() < 0x20 || ch.unicode() == 0x7f) {
                    badControl = true;
                    break;
                }
            }
            if (badControl) {
                edit->setAlert(true);
                edit->showAlertMessage(tr("不能包含制表符或控制字符"), 4000);
            } else if (text.startsWith(QLatin1Char('#'))) {
                edit->setAlert(true);
                edit->showAlertMessage(tr("不能以 # 开头"), 4000);
            }
        }
        showResult(tr("失败：快捷短语无效（%1）").arg(normalizeError), false);
        return;
    }

    PageBusyGuard guard(this, tr("正在保存快捷短语并部署 Rime…"));
    if (!guard.active()) {
        return;
    }
    ApplySettingsResult result;
    try {
        SettingsService service(paths_, environment_);
        result = service.applyQuickPhrases(normalized, true, true);
    } catch (...) {
        loadFromDisk();
        showResult(tr("失败：保存快捷短语时发生异常，配置未生效，请重试或手动重启 fcitx。"), false);
        return;
    }
    loadFromDisk();
    showResult(resultText(result.title, result.ok, result.detail, result.warnings), result.ok);
}

void QuickPhrasePage::reload()
{
    if (isBusy()) {
        return;
    }
    PageBusyGuard guard(this, tr("正在重新读取快捷短语…"));
    if (!guard.active()) {
        return;
    }
    bool ok = false;
    QString error;
    if (onEnvironmentChanged && !offline_) {
        onEnvironmentChanged();
        ok = loadOk_;
        error = loadError_;
    } else {
        loadFromDisk();
        ok = loadOk_;
        error = loadError_;
    }
    if (ok) {
        showResult(tr("成功：已从磁盘重新读取快捷短语。"), true);
    } else {
        showResult(error.isEmpty() ? tr("失败：读取快捷短语失败，请检查用户 Rime 词库。")
                                   : tr("失败：读取快捷短语失败（%1）").arg(error),
                   false);
    }
}

void QuickPhrasePage::showResult(const QString &text, bool ok)
{
    resultLabel_->setForegroundRole(ok ? DPalette::TextTitle : DPalette::TextWarning);
    resultLabel_->setText(text);
    resultLabel_->setVisible(true);
    if (onMessage) {
        onMessage(text, ok);
    }
}

} // namespace t9
