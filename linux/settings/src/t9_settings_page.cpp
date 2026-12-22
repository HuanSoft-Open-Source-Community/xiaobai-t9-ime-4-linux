// SPDX-License-Identifier: MIT
// T9 设置页实现：编辑 docs/rime-audit.md §5.7 的全部 T9 受管设置。
// 所有写入委托 SettingsService（公共核心库事务），界面只负责展示与触发。
#include "t9_settings_page.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <DPushButton>
#include <DSuggestButton>

#include "t9_check_box.h"
#include "t9linux/environment.h"
#include "settings_service.h"

namespace t9 {
namespace {

QLabel *makeTitle(const QString &text)
{
    auto *label = new QLabel(text);
    QFont font = label->font();
    font.setPointSizeF(font.pointSizeF() * 1.5);
    font.setBold(true);
    label->setFont(font);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

QLabel *makeBody(const QString &text)
{
    auto *label = new QLabel(text);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

QLabel *makeMuted(const QString &text)
{
    QLabel *label = makeBody(text);
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText, palette.color(QPalette::Disabled, QPalette::WindowText));
    label->setPalette(palette);
    return label;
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

QFormLayout *makeForm(QWidget *parent)
{
    auto *form = new QFormLayout(parent);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(10);
    return form;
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
    root->addWidget(pathLabel_);

    managedKeysLabel_ = makeMuted(managedKeysText());
    root->addWidget(managedKeysLabel_);

    offlineNote_ = makeMuted(tr("离线模式：应用设置与恢复默认已禁用。"));
    offlineNote_->setVisible(offline_);
    root->addWidget(offlineNote_);

    // 输入与候选
    inputGroup_ = new QGroupBox(tr("输入与候选"));
    QFormLayout *inputForm = makeForm(inputGroup_);
    learningBox_ = new T9CheckBox(tr("选词与改词记忆"));
    combineBox_ = new T9CheckBox(tr("短语组合"));
    spellingHintsBox_ = new T9CheckBox(tr("编码提示"));
    completionBox_ = new T9CheckBox(tr("超四字联想"));
    pageSizeSpin_ = new QSpinBox;
    pageSizeSpin_->setObjectName(QStringLiteral("t9PageSizeSpin"));
    pageSizeSpin_->setRange(1, 9);
    pageSizeSpin_->setSuffix(tr(" 个 / 页"));
    digitCodeBox_ = new T9CheckBox(tr("数字编码提示"));
    inputForm->addRow(learningBox_, makeMuted(tr("xiaobai/learning")));
    inputForm->addRow(combineBox_, makeMuted(tr("xiaobai/combine")));
    inputForm->addRow(spellingHintsBox_, makeMuted(tr("translator/spelling_hints：开启写 99，关闭写 0")));
    inputForm->addRow(completionBox_, makeMuted(tr("custom_phrase/enable_completion")));
    inputForm->addRow(pageSizeSpin_, makeMuted(tr("menu/page_size：每页候选数，默认 9")));
    inputForm->addRow(digitCodeBox_, makeMuted(tr("bmzs.txt：1 数字编码 / 0 拼音（无需重新部署）")));
    root->addWidget(inputGroup_);

    // 表情与联想
    expressionGroup_ = new QGroupBox(tr("表情与联想"));
    QFormLayout *expressionForm = makeForm(expressionGroup_);
    emojiBox_ = new T9CheckBox(tr("emoji 联想"));
    kaomojiBox_ = new T9CheckBox(tr("颜文字联想"));
    expressionForm->addRow(emojiBox_, makeMuted(tr("xiaobai/emoji：默认开启")));
    expressionForm->addRow(kaomojiBox_, makeMuted(tr("xiaobai/kaomoji：默认关闭")));
    root->addWidget(expressionGroup_);

    fileStatusLabel_ = makeMuted(QString());
    root->addWidget(fileStatusLabel_);

    // 7 键与方向键
    keysGroup_ = new QGroupBox(tr("7 键与方向键"));
    QFormLayout *keysForm = makeForm(keysGroup_);
    auto *delimiterRow = new QWidget;
    auto *delimiterLayout = new QHBoxLayout(delimiterRow);
    delimiterLayout->setContentsMargins(0, 0, 0, 0);
    delimiterLayout->setSpacing(16);
    delimiterSeparatorRadio_ = new QRadioButton(tr("分隔（默认）"));
    delimiterSeparatorRadio_->setObjectName(QStringLiteral("t9DelimiterSeparator"));
    delimiterFilterRadio_ = new QRadioButton(tr("筛选"));
    delimiterFilterRadio_->setObjectName(QStringLiteral("t9DelimiterFilter"));
    delimiterSeparatorRadio_->setChecked(true);
    delimiterLayout->addWidget(delimiterSeparatorRadio_);
    delimiterLayout->addWidget(delimiterFilterRadio_);
    delimiterLayout->addStretch(1);
    keysForm->addRow(new QLabel(tr("7 键")), delimiterRow);
    keysForm->addRow(makeMuted(tr(
        "speller/delimiter 与 speller/algebra：分隔模式下 7 断开音节，筛选模式下 7 参与筛选。")));

    auto *arrowRow = new QWidget;
    auto *arrowLayout = new QHBoxLayout(arrowRow);
    arrowLayout->setContentsMargins(0, 0, 0, 0);
    arrowLayout->setSpacing(16);
    arrowCursorRadio_ = new QRadioButton(tr("移动光标（默认）"));
    arrowCursorRadio_->setObjectName(QStringLiteral("t9ArrowCursor"));
    arrowPagingRadio_ = new QRadioButton(tr("候选翻页"));
    arrowPagingRadio_->setObjectName(QStringLiteral("t9ArrowPaging"));
    arrowCursorRadio_->setChecked(true);
    arrowLayout->addWidget(arrowCursorRadio_);
    arrowLayout->addWidget(arrowPagingRadio_);
    arrowLayout->addStretch(1);
    keysForm->addRow(new QLabel(tr("方向键")), arrowRow);
    keysForm->addRow(makeMuted(tr("key_binder/bindings：仅替换 Left / Right 两条绑定的 send。")));
    root->addWidget(keysGroup_);

    // 模糊音与多一码
    fuzzyGroup_ = new QGroupBox(tr("模糊音与多一码"));
    auto *fuzzyLayout = new QVBoxLayout(fuzzyGroup_);
    fuzzyLayout->setSpacing(8);
    QFormLayout *fuzzyForm = makeForm(fuzzyGroup_);
    duoyimaBox_ = new T9CheckBox(tr("多一码"));
    fuzzyForm->addRow(duoyimaBox_, makeMuted(tr("speller/algebra：多一码规则")));
    fuzzyLayout->addLayout(fuzzyForm);
    fuzzyLayout->addWidget(makeMuted(tr("19 组模糊音（speller/algebra；默认全部关闭，勾选即加入对应规则）")));
    auto *fuzzyGrid = new QGridLayout;
    fuzzyGrid->setHorizontalSpacing(16);
    fuzzyGrid->setVerticalSpacing(6);
    const QList<T9FuzzyRule> &rules = t9FuzzyRules();
    for (int i = 0; i < kT9FuzzyRuleCount && i < rules.size(); ++i) {
        auto *box = new T9CheckBox(QString::fromUtf8(rules.at(i).label));
        box->setObjectName(QStringLiteral("t9FuzzyRule%1").arg(i));
        box->setToolTip(tr("写入规则：%1").arg(QString::fromUtf8(rules.at(i).rule)));
        fuzzyBoxes_[static_cast<size_t>(i)] = box;
        fuzzyGrid->addWidget(box, i / 2, i % 2);
    }
    fuzzyGrid->setColumnStretch(0, 1);
    fuzzyGrid->setColumnStretch(1, 1);
    fuzzyLayout->addLayout(fuzzyGrid);
    root->addWidget(fuzzyGroup_);

    // 应用行为
    behaviorGroup_ = new QGroupBox(tr("应用行为"));
    auto *behaviorLayout = new QVBoxLayout(behaviorGroup_);
    behaviorLayout->setSpacing(6);
    deployBox_ = new T9CheckBox(tr("应用后重新部署 Rime（rime_deployer --build）"));
    reloadBox_ = new T9CheckBox(tr("应用后重载 fcitx（仅在 fcitx 正在运行时）"));
    deployBox_->setChecked(true);
    reloadBox_->setChecked(true);
    behaviorLayout->addWidget(deployBox_);
    behaviorLayout->addWidget(reloadBox_);
    behaviorLayout->addWidget(makeMuted(tr(
        "部署或重载失败会如实报错，设置文件不会自动回滚；可修正后重试，或点击“恢复默认”。")));
    root->addWidget(behaviorGroup_);

    // 操作按钮
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    applyBtn_ = new Dtk::Widget::DSuggestButton(tr("应用设置"));
    applyBtn_->setObjectName(QStringLiteral("t9ApplyButton"));
    resetBtn_ = new Dtk::Widget::DPushButton(tr("恢复默认"));
    resetBtn_->setObjectName(QStringLiteral("t9ResetButton"));
    reloadBtn_ = new Dtk::Widget::DPushButton(tr("重新读取"));
    reloadBtn_->setObjectName(QStringLiteral("t9ReloadButton"));
    buttons->addWidget(applyBtn_);
    buttons->addWidget(resetBtn_);
    buttons->addWidget(reloadBtn_);
    buttons->addStretch(1);
    root->addLayout(buttons);

    resultLabel_ = makeBody(QString());
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);

    hintLabel_ = makeMuted(QString());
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

    const FcitxFramework framework = environment_.activeFramework;
    if (framework == FcitxFramework::Unknown) {
        setWidgets(T9Settings::defaults());
        setFormEnabled(false);
        const bool uos = isUosEnvironment(environment_);
        pathLabel_->setText(uos
            ? tr("未识别到受支持的输入法框架（UOS V20 需要 fcitx4），无法定位用户 Rime 目录。")
            : tr("未识别到受支持的输入法框架（fcitx4 / fcitx5），无法定位用户 Rime 目录。"));
        updateSchemeFileStatus();
        hintLabel_->setText(uos
            ? tr("请安装并启用 fcitx-rime，或使用一键部署工具完成部署，然后点击“重新读取”。")
            : tr("请安装并启用 fcitx5-rime（或 fcitx-rime），或使用一键部署工具完成部署，然后点击“重新读取”。"));
        hintLabel_->setVisible(true);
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
    if (offline_)
        return;
    if (environment_.activeFramework == FcitxFramework::Unknown) {
        showResult(isUosEnvironment(environment_)
                       ? tr("[失败] 未识别到受支持的输入法框架（UOS V20 需要 fcitx4），无法写入设置。")
                       : tr("[失败] 未识别到受支持的输入法框架（fcitx4 / fcitx5），无法写入设置。"),
                   false);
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
    if (onMessage)
        onMessage(tr("正在写入 T9 设置…"), true);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    SettingsService service(paths_, environment_);
    const ApplySettingsResult result = service.applySettings(normalized, deploy, reloadAfter);
    QApplication::restoreOverrideCursor();

    loadFromDisk();
    showResult(resultText(result.title, result.ok, result.detail, result.warnings), result.ok);
}

void T9SettingsPage::resetDefaults()
{
    if (offline_)
        return;
    if (environment_.activeFramework == FcitxFramework::Unknown) {
        showResult(isUosEnvironment(environment_)
                       ? tr("[失败] 未识别到受支持的输入法框架（UOS V20 需要 fcitx4），无法写入设置。")
                       : tr("[失败] 未识别到受支持的输入法框架（fcitx4 / fcitx5），无法写入设置。"),
                   false);
        return;
    }

    const bool deploy = deployBox_->isChecked();
    const bool reloadAfter = reloadBox_->isChecked();
    if (onMessage)
        onMessage(tr("正在恢复 T9 默认设置…"), true);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    SettingsService service(paths_, environment_);
    const ApplySettingsResult result = service.resetDefaults(deploy, reloadAfter);
    QApplication::restoreOverrideCursor();

    loadFromDisk();
    showResult(resultText(result.title, result.ok, result.detail, result.warnings), result.ok);
}

void T9SettingsPage::reload()
{
    if (onMessage)
        onMessage(tr("正在重新读取设置…"), true);
    if (onEnvironmentChanged && !offline_)
        onEnvironmentChanged();
    else
        loadFromDisk();
    showResult(tr("[成功] 已从磁盘重新读取设置。"), true);
}

void T9SettingsPage::showResult(const QString &text, bool ok)
{
    resultLabel_->setText(text);
    resultLabel_->setVisible(true);
    if (onMessage)
        onMessage(text, ok);
}

} // namespace t9
