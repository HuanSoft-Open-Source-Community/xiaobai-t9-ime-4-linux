// SPDX-License-Identifier: GPL-3.0-or-later
// T9 设置页实现：编辑 docs/rime-audit.md §5.7 的全部 T9 受管设置。
// 所有写入委托 SettingsService（公共核心库事务），界面只负责展示与触发。
// 界面全部使用 DTK 原生控件与 DPalette/DFontSizeManager 语义角色，不写 QSS、不自绘控件。
#include "t9_settings_page.h"

#include <QApplication>
#include <QAbstractButton>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <DFontSizeManager>
#include <DFrame>
#include <DLabel>
#include <DPalette>
#include <DPushButton>
#include <DSpinBox>
#include <DSuggestButton>
#include <DSwitchButton>

#include "settings_service.h"

using namespace Dtk::Widget;

namespace t9 {
namespace {

// 保留原有“已开启/已关闭”状态文字的可访问描述、动态属性与翻译上下文（T9CheckBox），
// 使既有翻译条目与辅助技术读取方式继续有效；视觉状态由 DTK 原生控件与 DLabel 呈现。
QString stateTextFor(bool checked)
{
    return checked ? QCoreApplication::translate("T9CheckBox", "已开启")
                   : QCoreApplication::translate("T9CheckBox", "已关闭");
}

Dtk::Widget::DLabel *makeTitle(const QString &text)
{
    auto *label = new Dtk::Widget::DLabel(text);
    label->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T4, QFont::DemiBold);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

Dtk::Widget::DLabel *makeBody(const QString &text)
{
    auto *label = new Dtk::Widget::DLabel(text);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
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

Dtk::Widget::DLabel *makeStateLabel(QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(parent);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    label->setTextFormat(Qt::PlainText);
    return label;
}

void syncStateIndicator(Dtk::Widget::DSwitchButton *box, Dtk::Widget::DLabel *stateLabel)
{
    const bool checked = box->isChecked();
    const QString state = stateTextFor(checked);
    box->setAccessibleDescription(state);
    box->setProperty("t9StateText", state);
    box->setProperty("t9Checked", checked);
    if (stateLabel) {
        stateLabel->setText(state);
        stateLabel->setForegroundRole(checked ? DPalette::TextTitle : DPalette::TextTips);
    }
}

/// 给 DTK 原生开关附带可见的“已开启/已关闭”状态标签，并同步可访问描述与属性。
/// 开关本身由 DTK 样式绘制（键盘 Space 可切换），不进行任何自绘。
void bindStateIndicator(Dtk::Widget::DSwitchButton *box, Dtk::Widget::DLabel *stateLabel = nullptr)
{
    QObject::connect(box, &QAbstractButton::toggled, box, [box, stateLabel](bool) {
        syncStateIndicator(box, stateLabel);
    });
    syncStateIndicator(box, stateLabel);
}

/// 开关行标题：开关本身不绘制文字，由旁边的 DLabel 显示名称。
Dtk::Widget::DLabel *makeSwitchTitle(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

/// 开关行：DTK 原生开关 + 名称标签 + 状态标签，放在表单左侧标签列；说明文字放在右侧字段列。
struct CheckRow {
    Dtk::Widget::DSwitchButton *box = nullptr;
    QWidget *widget = nullptr;
};

CheckRow makeCheckRow(const QString &text, QWidget *parent)
{
    CheckRow row;
    row.box = new Dtk::Widget::DSwitchButton(parent);
    row.box->setText(text);
    row.box->setAccessibleName(text);
    auto *titleLabel = makeSwitchTitle(text, parent);
    auto *stateLabel = makeStateLabel(parent);
    bindStateIndicator(row.box, stateLabel);
    row.widget = new QWidget(parent);
    auto *layout = new QHBoxLayout(row.widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    layout->addWidget(row.box);
    layout->addWidget(titleLabel);
    layout->addWidget(stateLabel);
    layout->addStretch(1);
    return row;
}

/// 受管键清单：与 SettingsStore::managedSchemaKeys()/managedDefaultKeys() 及 bmzs.txt 保持一致。
QString managedKeysText()
{
    return T9SettingsPage::tr(
        "受管键：xiaobai_simp.custom.yaml（xiaobai/learning、xiaobai/combine、"
        "translator/spelling_hints、custom_phrase/enable_completion、xiaobai/emoji、"
        "xiaobai/kaomoji、speller/delimiter、speller/algebra、key_binder/bindings）；"
        "default.custom.yaml（menu/page_size）；bmzs.txt。其他键原样保留。");
}

QString resultText(const QString &title, bool ok, const QString &detail, const QStringList &warnings)
{
    QString text = (ok ? T9SettingsPage::tr("[成功] ") : T9SettingsPage::tr("[失败] ")) + title;
    if (!detail.isEmpty())
        text += T9SettingsPage::tr("：") + detail;
    for (const QString &warning : warnings) {
        if (!warning.isEmpty())
            text += QLatin1Char('\n') + T9SettingsPage::tr("提示：") + warning;
    }
    return text;
}

QFormLayout *makeForm()
{
    auto *form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(10);
    return form;
}

/// DTK 面板：DFrame 圆角 + ItemBackground 背景 + T6 DemiBold 面板标题。
struct Panel {
    Dtk::Widget::DFrame *frame = nullptr;
    QVBoxLayout *layout = nullptr;
};

Panel makePanel(const QString &title, QWidget *parent)
{
    Panel panel;
    panel.frame = new Dtk::Widget::DFrame(parent);
    panel.frame->setFrameRounded(true);
    panel.frame->setBackgroundRole(DPalette::ItemBackground);
    panel.layout = new QVBoxLayout(panel.frame);
    panel.layout->setContentsMargins(16, 14, 16, 14);
    panel.layout->setSpacing(10);

    auto *titleLabel = new Dtk::Widget::DLabel(title, panel.frame);
    titleLabel->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(titleLabel, DFontSizeManager::T6, QFont::DemiBold);
    titleLabel->setTextFormat(Qt::PlainText);
    panel.layout->addWidget(titleLabel);
    return panel;
}

} // namespace

T9SettingsPage::T9SettingsPage(const XdgPaths &paths, bool offline, QWidget *parent)
    : SettingsPage(parent), paths_(paths), offline_(offline)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(12);

    root->addWidget(makeTitle(tr("T9 设置")));
    root->addWidget(makeMuted(tr(
        "管理 T9 全部受管设置；仅写入用户 Rime 目录的 custom patch 与 bmzs.txt，不修改共享方案文件。")));

    pathLabel_ = makeMuted(QString());
    pathLabel_->setObjectName(QStringLiteral("t9PathLabel"));
    root->addWidget(pathLabel_);

    managedKeysLabel_ = makeMuted(managedKeysText());
    managedKeysLabel_->setObjectName(QStringLiteral("t9ManagedKeys"));
    root->addWidget(managedKeysLabel_);

    offlineNote_ = makeWarning(tr("离线模式：应用设置与恢复默认已禁用。"));
    offlineNote_->setObjectName(QStringLiteral("t9OfflineNote"));
    offlineNote_->setVisible(offline_);
    root->addWidget(offlineNote_);

    // 输入与候选
    Panel inputPanel = makePanel(tr("输入与候选"), this);
    inputGroup_ = inputPanel.frame;
    inputGroup_->setObjectName(QStringLiteral("t9InputGroup"));
    QFormLayout *inputForm = makeForm();
    {
        const CheckRow row = makeCheckRow(tr("选词与改词记忆"), inputGroup_);
        learningBox_ = row.box;
        inputForm->addRow(row.widget, makeMuted(tr("xiaobai/learning")));
    }
    {
        const CheckRow row = makeCheckRow(tr("短语组合"), inputGroup_);
        combineBox_ = row.box;
        inputForm->addRow(row.widget, makeMuted(tr("xiaobai/combine")));
    }
    {
        const CheckRow row = makeCheckRow(tr("编码提示"), inputGroup_);
        spellingHintsBox_ = row.box;
        inputForm->addRow(row.widget,
                          makeMuted(tr("translator/spelling_hints：开启写 99，关闭写 0")));
    }
    {
        const CheckRow row = makeCheckRow(tr("超四字联想"), inputGroup_);
        completionBox_ = row.box;
        inputForm->addRow(row.widget, makeMuted(tr("custom_phrase/enable_completion")));
    }
    pageSizeSpin_ = new Dtk::Widget::DSpinBox(inputGroup_);
    pageSizeSpin_->setObjectName(QStringLiteral("t9PageSizeSpin"));
    pageSizeSpin_->setRange(1, 9);
    pageSizeSpin_->setSuffix(tr(" 个 / 页"));
    pageSizeSpin_->setAccessibleName(tr("每页候选数"));
    inputForm->addRow(pageSizeSpin_, makeMuted(tr("menu/page_size：每页候选数，默认 9")));
    {
        const CheckRow row = makeCheckRow(tr("数字编码提示"), inputGroup_);
        digitCodeBox_ = row.box;
        inputForm->addRow(row.widget, makeMuted(tr("bmzs.txt：1 数字编码 / 0 拼音（无需重新部署）")));
    }
    inputPanel.layout->addLayout(inputForm);
    root->addWidget(inputGroup_);

    // 表情与联想
    Panel expressionPanel = makePanel(tr("表情与联想"), this);
    expressionGroup_ = expressionPanel.frame;
    expressionGroup_->setObjectName(QStringLiteral("t9ExpressionGroup"));
    QFormLayout *expressionForm = makeForm();
    {
        const CheckRow row = makeCheckRow(tr("emoji 联想"), expressionGroup_);
        emojiBox_ = row.box;
        expressionForm->addRow(row.widget, makeMuted(tr("xiaobai/emoji：默认开启")));
    }
    {
        const CheckRow row = makeCheckRow(tr("颜文字联想"), expressionGroup_);
        kaomojiBox_ = row.box;
        expressionForm->addRow(row.widget, makeMuted(tr("xiaobai/kaomoji：默认关闭")));
    }
    expressionPanel.layout->addLayout(expressionForm);
    root->addWidget(expressionGroup_);

    fileStatusLabel_ = makeMuted(QString());
    fileStatusLabel_->setObjectName(QStringLiteral("t9FileStatus"));
    root->addWidget(fileStatusLabel_);

    // 7 键与方向键
    Panel keysPanel = makePanel(tr("7 键与方向键"), this);
    keysGroup_ = keysPanel.frame;
    keysGroup_->setObjectName(QStringLiteral("t9KeysGroup"));
    QFormLayout *keysForm = makeForm();
    auto *delimiterRow = new QWidget(keysGroup_);
    auto *delimiterLayout = new QHBoxLayout(delimiterRow);
    delimiterLayout->setContentsMargins(0, 0, 0, 0);
    delimiterLayout->setSpacing(16);
    delimiterSeparatorRadio_ = new Dtk::Widget::DRadioButton(tr("分隔（默认）"), delimiterRow);
    delimiterSeparatorRadio_->setObjectName(QStringLiteral("t9DelimiterSeparator"));
    delimiterFilterRadio_ = new Dtk::Widget::DRadioButton(tr("筛选"), delimiterRow);
    delimiterFilterRadio_->setObjectName(QStringLiteral("t9DelimiterFilter"));
    delimiterSeparatorRadio_->setChecked(true);
    delimiterLayout->addWidget(delimiterSeparatorRadio_);
    delimiterLayout->addWidget(delimiterFilterRadio_);
    delimiterLayout->addStretch(1);
    keysForm->addRow(makeMuted(tr("7 键")), delimiterRow);
    keysForm->addRow(makeMuted(tr(
        "speller/delimiter 与 speller/algebra：分隔模式下 7 断开音节，筛选模式下 7 参与筛选。")));

    auto *arrowRow = new QWidget(keysGroup_);
    auto *arrowLayout = new QHBoxLayout(arrowRow);
    arrowLayout->setContentsMargins(0, 0, 0, 0);
    arrowLayout->setSpacing(16);
    arrowCursorRadio_ = new Dtk::Widget::DRadioButton(tr("移动光标（默认）"), arrowRow);
    arrowCursorRadio_->setObjectName(QStringLiteral("t9ArrowCursor"));
    arrowPagingRadio_ = new Dtk::Widget::DRadioButton(tr("候选翻页"), arrowRow);
    arrowPagingRadio_->setObjectName(QStringLiteral("t9ArrowPaging"));
    arrowCursorRadio_->setChecked(true);
    arrowLayout->addWidget(arrowCursorRadio_);
    arrowLayout->addWidget(arrowPagingRadio_);
    arrowLayout->addStretch(1);
    keysForm->addRow(makeMuted(tr("方向键")), arrowRow);
    keysForm->addRow(makeMuted(tr("key_binder/bindings：仅替换 Left / Right 两条绑定的 send。")));
    keysPanel.layout->addLayout(keysForm);
    root->addWidget(keysGroup_);

    // 模糊音与多一码（单一 QVBoxLayout，避免历史上 QGroupBox 上的双布局问题）
    Panel fuzzyPanel = makePanel(tr("模糊音与多一码"), this);
    fuzzyGroup_ = fuzzyPanel.frame;
    fuzzyGroup_->setObjectName(QStringLiteral("t9FuzzyGroup"));
    QFormLayout *fuzzyForm = makeForm();
    {
        const CheckRow row = makeCheckRow(tr("多一码"), fuzzyGroup_);
        duoyimaBox_ = row.box;
        fuzzyForm->addRow(row.widget, makeMuted(tr("speller/algebra：多一码规则")));
    }
    fuzzyPanel.layout->addLayout(fuzzyForm);
    fuzzyPanel.layout->addWidget(
        makeMuted(tr("19 组模糊音（speller/algebra；默认全部关闭，勾选即加入对应规则）")));
    auto *fuzzyGrid = new QGridLayout;
    fuzzyGrid->setHorizontalSpacing(16);
    fuzzyGrid->setVerticalSpacing(6);
    const QList<T9FuzzyRule> &rules = t9FuzzyRules();
    for (int i = 0; i < kT9FuzzyRuleCount && i < rules.size(); ++i) {
        auto *cell = new QWidget(fuzzyGroup_);
        auto *cellLayout = new QHBoxLayout(cell);
        cellLayout->setContentsMargins(0, 0, 0, 0);
        cellLayout->setSpacing(8);
        const QString ruleLabel = QString::fromUtf8(rules.at(i).label);
        auto *box = new Dtk::Widget::DSwitchButton(cell);
        box->setText(ruleLabel);
        box->setAccessibleName(ruleLabel);
        box->setObjectName(QStringLiteral("t9FuzzyRule%1").arg(i));
        box->setToolTip(tr("写入规则：%1").arg(QString::fromUtf8(rules.at(i).rule)));
        auto *titleLabel = makeSwitchTitle(ruleLabel, cell);
        auto *stateLabel = makeStateLabel(cell);
        bindStateIndicator(box, stateLabel);
        cellLayout->addWidget(box);
        cellLayout->addWidget(titleLabel);
        cellLayout->addWidget(stateLabel);
        cellLayout->addStretch(1);
        fuzzyBoxes_[static_cast<size_t>(i)] = box;
        fuzzyGrid->addWidget(cell, i / 2, i % 2);
    }
    fuzzyGrid->setColumnStretch(0, 1);
    fuzzyGrid->setColumnStretch(1, 1);
    fuzzyPanel.layout->addLayout(fuzzyGrid);
    root->addWidget(fuzzyGroup_);

    // 应用行为
    Panel behaviorPanel = makePanel(tr("应用行为"), this);
    behaviorGroup_ = behaviorPanel.frame;
    behaviorGroup_->setObjectName(QStringLiteral("t9BehaviorGroup"));
    {
        const CheckRow row = makeCheckRow(
            tr("应用后重新部署 Rime（rime_deployer --build）"), behaviorGroup_);
        deployBox_ = row.box;
        deployBox_->setChecked(true);
        behaviorPanel.layout->addWidget(row.widget);
    }
    {
        const CheckRow row = makeCheckRow(
            tr("应用后重载 fcitx（仅在 fcitx 正在运行时）"), behaviorGroup_);
        reloadBox_ = row.box;
        reloadBox_->setChecked(true);
        behaviorPanel.layout->addWidget(row.widget);
    }
    behaviorPanel.layout->addWidget(makeMuted(tr(
        "部署或重载失败会如实报错，设置文件不会自动回滚；可修正后重试，或点击“恢复默认”。")));
    root->addWidget(behaviorGroup_);

    // 操作按钮
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    applyBtn_ = new Dtk::Widget::DSuggestButton(tr("应用设置"), this);
    applyBtn_->setObjectName(QStringLiteral("t9ApplyButton"));
    resetBtn_ = new Dtk::Widget::DPushButton(tr("恢复默认"), this);
    resetBtn_->setObjectName(QStringLiteral("t9ResetButton"));
    reloadBtn_ = new Dtk::Widget::DPushButton(tr("重新读取"), this);
    reloadBtn_->setObjectName(QStringLiteral("t9ReloadButton"));
    registerBusyButton(applyBtn_);
    registerBusyButton(resetBtn_);
    registerBusyButton(reloadBtn_);
    buttons->addWidget(applyBtn_);
    buttons->addWidget(resetBtn_);
    buttons->addWidget(reloadBtn_);
    buttons->addStretch(1);
    root->addLayout(buttons);

    resultLabel_ = makeBody(QString());
    resultLabel_->setObjectName(QStringLiteral("t9ResultLabel"));
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);

    hintLabel_ = makeWarning(QString());
    hintLabel_->setObjectName(QStringLiteral("t9HintLabel"));
    hintLabel_->setVisible(false);
    root->addWidget(hintLabel_);

    root->addStretch(1);

    connect(applyBtn_, &QPushButton::clicked, this, [this]() { applySettings(); });
    connect(resetBtn_, &QPushButton::clicked, this, [this]() { resetDefaults(); });
    connect(reloadBtn_, &QPushButton::clicked, this, [this]() { reload(); });

    loadFromDisk();
}

void T9SettingsPage::setEnvironment(const Environment &environment)
{
    environment_ = environment;
    loadFromDisk();
}

void T9SettingsPage::refresh()
{
    loadFromDisk();
}

T9Settings T9SettingsPage::settingsFromWidgets() const
{
    T9Settings settings = T9Settings::defaults();
    settings.learning = learningBox_->isChecked();
    settings.combine = combineBox_->isChecked();
    settings.spellingHints = spellingHintsBox_->isChecked();
    settings.completion = completionBox_->isChecked();
    settings.emoji = emojiBox_->isChecked();
    settings.kaomoji = kaomojiBox_->isChecked();
    settings.duoyima = duoyimaBox_->isChecked();
    settings.delimiter = delimiterFilterRadio_->isChecked() ? T9DelimiterMode::Filter
                                                             : T9DelimiterMode::Separator;
    settings.arrow = arrowPagingRadio_->isChecked() ? T9ArrowMode::Paging : T9ArrowMode::Cursor;
    for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
        settings.fuzzy[static_cast<size_t>(i)] = fuzzyBoxes_[static_cast<size_t>(i)]
                                                 && fuzzyBoxes_[static_cast<size_t>(i)]->isChecked();
    }
    settings.pageSize = pageSizeSpin_->value();
    settings.digitCode = digitCodeBox_->isChecked();
    return settings;
}

void T9SettingsPage::setWidgets(const T9Settings &settings)
{
    learningBox_->setChecked(settings.learning);
    combineBox_->setChecked(settings.combine);
    spellingHintsBox_->setChecked(settings.spellingHints);
    completionBox_->setChecked(settings.completion);
    emojiBox_->setChecked(settings.emoji);
    kaomojiBox_->setChecked(settings.kaomoji);
    duoyimaBox_->setChecked(settings.duoyima);
    const bool filter = settings.delimiter == T9DelimiterMode::Filter;
    delimiterFilterRadio_->setChecked(filter);
    delimiterSeparatorRadio_->setChecked(!filter);
    const bool paging = settings.arrow == T9ArrowMode::Paging;
    arrowPagingRadio_->setChecked(paging);
    arrowCursorRadio_->setChecked(!paging);
    for (int i = 0; i < kT9FuzzyRuleCount; ++i) {
        if (fuzzyBoxes_[static_cast<size_t>(i)])
            fuzzyBoxes_[static_cast<size_t>(i)]->setChecked(settings.fuzzy[static_cast<size_t>(i)]);
    }
    pageSizeSpin_->setValue(qBound(1, settings.pageSize, 9));
    digitCodeBox_->setChecked(settings.digitCode);
}

void T9SettingsPage::setFormEnabled(bool enabled)
{
    const bool allowEdit = enabled && !offline_;
    inputGroup_->setEnabled(allowEdit);
    expressionGroup_->setEnabled(allowEdit);
    keysGroup_->setEnabled(allowEdit);
    fuzzyGroup_->setEnabled(allowEdit);
    behaviorGroup_->setEnabled(allowEdit);
    applyBtn_->setEnabled(allowEdit);
    resetBtn_->setEnabled(allowEdit);
    reloadBtn_->setEnabled(true);
}

void T9SettingsPage::updateSchemeFileStatus()
{
    const FcitxFramework framework = environment_.activeFramework;
    if (framework == FcitxFramework::Unknown) {
        fileStatusLabel_->setText(tr("未识别到输入法框架，无法检查方案文件。"));
        return;
    }

    struct RequiredFile {
        QString path;
        QString purpose;
        bool exists;
    };
    const QString rimeDir = paths_.rimeUserDir(framework);
    QList<RequiredFile> files = {
        {QStringLiteral("lua/xiaobai_emoji.lua"), tr("emoji 联想"), false},
        {QStringLiteral("lua/xiaobai_kaomoji.lua"), tr("颜文字联想"), false},
        {QStringLiteral("dicts/ywz.dict.yaml"), tr("颜文字词典"), false},
        {QStringLiteral("lua/xiaobai_learning.lua"), tr("选词记忆与短语组合"), false},
        {QStringLiteral("lua/t9_code_comment.lua"), tr("编码提示"), false},
    };
    bool anyMissing = false;
    QStringList lines;
    lines << tr("所需方案文件（%1）：").arg(rimeDir);
    for (RequiredFile &file : files) {
        file.exists = QFileInfo::exists(QDir(rimeDir).filePath(file.path));
        if (!file.exists)
            anyMissing = true;
        lines << tr("%1：%2（%3）").arg(file.path, file.exists ? tr("已就绪") : tr("缺失"),
                                       file.purpose);
    }
    if (anyMissing)
        lines << tr("缺失项请通过部署安装器补齐方案文件后重新部署。");
    fileStatusLabel_->setText(lines.join(QLatin1Char('\n')));
}

void T9SettingsPage::loadFromDisk()
{
    offlineNote_->setVisible(offline_);
    managedKeysLabel_->setText(managedKeysText());
    lastLoadOk_ = true;
    lastLoadError_.clear();

    const FcitxFramework framework = environment_.activeFramework;
    if (framework == FcitxFramework::Unknown) {
        setWidgets(T9Settings::defaults());
        setFormEnabled(false);
        pathLabel_->setText(tr("未识别到受支持的输入法框架（fcitx4 / fcitx5），无法定位用户 Rime 目录。"));
        updateSchemeFileStatus();
        hintLabel_->setText(tr(
            "请安装并启用 fcitx5-rime（或 fcitx-rime），或使用一键部署工具完成部署，然后点击“重新读取”。"));
        hintLabel_->setVisible(true);
        lastLoadOk_ = false;
        lastLoadError_ = tr("未识别到受支持的输入法框架（fcitx4 / fcitx5）");
        return;
    }

    SettingsStore store(paths_, framework);
    const SettingsLoadResult loaded = store.load();
    pathLabel_->setText(tr("用户方案目录：%1\n受管文件：xiaobai_simp.custom.yaml、default.custom.yaml、bmzs.txt")
                            .arg(store.rimeUserDir()));

    QStringList hints;
    for (const QString &warning : loaded.warnings)
        hints << tr("读取提示：%1").arg(warning);
    if (!loaded.ok)
        hints << tr("读取失败：%1").arg(loaded.error);
    lastLoadOk_ = loaded.ok;
    lastLoadError_ = loaded.error;
    if (offline_)
        hints << tr("离线模式：应用设置与恢复默认已禁用。");
    hintLabel_->setText(hints.join(QLatin1Char('\n')));
    hintLabel_->setVisible(!hints.isEmpty());

    setWidgets(loaded.ok ? loaded.settings : T9Settings::defaults());
    setFormEnabled(loaded.ok);
    updateSchemeFileStatus();
    if (!loaded.ok)
        showResult(tr("[失败] 读取设置失败：%1").arg(loaded.error), false);
}

void T9SettingsPage::applySettings()
{
    if (offline_ || isBusy())
        return;
    if (environment_.activeFramework == FcitxFramework::Unknown) {
        showResult(tr("[失败] 未识别到受支持的输入法框架（fcitx4 / fcitx5），无法写入设置。"), false);
        return;
    }

    const T9Settings input = settingsFromWidgets();
    T9Settings normalized;
    QString normalizeError;
    if (!SettingsStore::normalize(input, &normalized, &normalizeError)) {
        showResult(tr("[失败] 设置无效：%1").arg(normalizeError), false);
        return;
    }

    const bool deploy = deployBox_->isChecked();
    const bool reloadAfter = reloadBox_->isChecked();
    PageBusyGuard guard(this, tr("正在写入 T9 设置…"));
    if (!guard.active())
        return;
    ApplySettingsResult result;
    try {
        SettingsService service(paths_, environment_);
        result = service.applySettings(normalized, deploy, reloadAfter);
    } catch (...) {
        loadFromDisk();
        showResult(tr("[失败] 写入 T9 设置时发生异常，配置已保留但未生效，可重试或手动重启 fcitx。"),
                   false);
        return;
    }
    loadFromDisk();
    showResult(resultText(result.title, result.ok, result.detail, result.warnings), result.ok);
}

void T9SettingsPage::resetDefaults()
{
    if (offline_ || isBusy())
        return;
    if (environment_.activeFramework == FcitxFramework::Unknown) {
        showResult(tr("[失败] 未识别到受支持的输入法框架（fcitx4 / fcitx5），无法写入设置。"), false);
        return;
    }

    const bool deploy = deployBox_->isChecked();
    const bool reloadAfter = reloadBox_->isChecked();
    PageBusyGuard guard(this, tr("正在恢复 T9 默认设置…"));
    if (!guard.active())
        return;
    ApplySettingsResult result;
    try {
        SettingsService service(paths_, environment_);
        result = service.resetDefaults(deploy, reloadAfter);
    } catch (...) {
        loadFromDisk();
        showResult(tr("[失败] 恢复默认设置时发生异常，配置已保留但未生效，可重试或手动重启 fcitx。"),
                   false);
        return;
    }
    loadFromDisk();
    showResult(resultText(result.title, result.ok, result.detail, result.warnings), result.ok);
}

void T9SettingsPage::reload()
{
    if (isBusy())
        return;
    bool ok = false;
    QString error;
    PageBusyGuard guard(this, tr("正在重新读取设置…"));
    if (!guard.active())
        return;
    if (onEnvironmentChanged && !offline_) {
        // 主窗口环境探测完成后会调用本页 loadFromDisk()；读取失败会通过 showResult 报告。
        onEnvironmentChanged();
        ok = lastLoadOk_;
        if (!ok)
            error = lastLoadError_;
    } else {
        loadFromDisk();
        ok = lastLoadOk_;
        if (!ok)
            error = lastLoadError_;
    }
    if (ok) {
        showResult(tr("[成功] 已从磁盘重新读取设置。"), true);
    } else {
        showResult(error.isEmpty() ? tr("[失败] 读取设置失败，请检查用户 Rime 目录。")
                                   : tr("[失败] 读取设置失败：%1").arg(error),
                   false);
    }
}

void T9SettingsPage::showResult(const QString &text, bool ok)
{
    resultLabel_->setForegroundRole(ok ? DPalette::TextTitle : DPalette::TextWarning);
    resultLabel_->setText(text);
    resultLabel_->setVisible(true);
    if (onMessage)
        onMessage(text, ok);
}

} // namespace t9
