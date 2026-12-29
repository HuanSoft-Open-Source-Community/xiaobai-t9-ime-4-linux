// SPDX-License-Identifier: GPL-3.0-or-later
// T9 设置页实现：编辑 T9 受管设置，写入委托 SettingsService。
#include "t9_settings_page.h"

#include <QApplication>
#include <QAbstractButton>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <DArrowLineDrawer>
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

Dtk::Widget::DLabel *makeSwitchTitle(const QString &text, QWidget *parent)
{
    auto *label = new Dtk::Widget::DLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    DFontSizeManager::instance()->bind(label, DFontSizeManager::T8);
    return label;
}

/// 同步开关的可访问状态与测试/集成属性（不在界面重复绘制状态文字）。
void syncStateIndicator(Dtk::Widget::DSwitchButton *box)
{
    const bool checked = box->isChecked();
    const QString state = stateTextFor(checked);
    box->setAccessibleDescription(state);
    box->setProperty("t9StateText", state);
    box->setProperty("t9Checked", checked);
}

void bindStateIndicator(Dtk::Widget::DSwitchButton *box)
{
    QObject::connect(box, &QAbstractButton::toggled, box, [box](bool) { syncStateIndicator(box); });
    syncStateIndicator(box);
}

struct SwitchRow {
    Dtk::Widget::DSwitchButton *box = nullptr;
    QWidget *widget = nullptr;
};

/// 标准设置行：左侧名称，右侧 DTK 原生开关。
SwitchRow makeSwitchRow(const QString &title, const QString &tip, QWidget *parent)
{
    SwitchRow row;
    row.widget = new QWidget(parent);
    auto *layout = new QHBoxLayout(row.widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    auto *label = makeSwitchTitle(title, row.widget);
    row.box = new Dtk::Widget::DSwitchButton(row.widget);
    row.box->setText(title);
    row.box->setAccessibleName(title);
    row.box->setToolTip(tip);
    label->setBuddy(row.box);
    bindStateIndicator(row.box);

    layout->addWidget(label, 1);
    layout->addWidget(row.box, 0, Qt::AlignRight | Qt::AlignVCenter);
    return row;
}

QString resultText(const QString &title, bool ok, const QString &detail, const QStringList &warnings)
{
    QString text = (ok ? T9SettingsPage::tr("成功：%1") : T9SettingsPage::tr("失败：%1")).arg(title);
    if (!detail.isEmpty())
        text += T9SettingsPage::tr("（%1）").arg(detail);
    for (const QString &warning : warnings) {
        if (!warning.isEmpty())
            text += QLatin1Char('\n') + T9SettingsPage::tr("提示：%1").arg(warning);
    }
    return text;
}

/// DTK 面板：DFrame 圆角 + ItemBackground 背景 + T6 DemiBold 标题 + 紧凑行间距。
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
    panel.layout->setContentsMargins(16, 10, 16, 10);
    panel.layout->setSpacing(6);

    auto *titleLabel = new Dtk::Widget::DLabel(title, panel.frame);
    titleLabel->setForegroundRole(DPalette::TextTitle);
    DFontSizeManager::instance()->bind(titleLabel, DFontSizeManager::T6, QFont::DemiBold);
    titleLabel->setTextFormat(Qt::PlainText);
    panel.layout->addWidget(titleLabel);
    return panel;
}

QGridLayout *makeRowGrid()
{
    auto *grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(4);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 0);
    return grid;
}

} // namespace

T9SettingsPage::T9SettingsPage(const XdgPaths &paths, bool offline, QWidget *parent)
    : SettingsPage(parent), paths_(paths), offline_(offline)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(10);

    auto *header = new QHBoxLayout;
    header->setSpacing(8);
    header->addWidget(makeTitle(tr("T9 设置")));
    header->addStretch(1);
    reloadBtn_ = new Dtk::Widget::DPushButton(tr("重新读取"), this);
    reloadBtn_->setObjectName(QStringLiteral("t9ReloadButton"));
    resetBtn_ = new Dtk::Widget::DPushButton(tr("恢复默认"), this);
    resetBtn_->setObjectName(QStringLiteral("t9ResetButton"));
    applyBtn_ = new Dtk::Widget::DSuggestButton(tr("应用设置"), this);
    applyBtn_->setObjectName(QStringLiteral("t9ApplyButton"));
    registerBusyButton(applyBtn_);
    registerBusyButton(resetBtn_);
    registerBusyButton(reloadBtn_);
    header->addWidget(reloadBtn_);
    header->addWidget(resetBtn_);
    header->addWidget(applyBtn_);
    root->addLayout(header);

    hintLabel_ = makeWarning(QString());
    hintLabel_->setObjectName(QStringLiteral("t9HintLabel"));
    hintLabel_->setVisible(false);
    root->addWidget(hintLabel_);

    fileStatusLabel_ = makeWarning(QString());
    fileStatusLabel_->setObjectName(QStringLiteral("t9FileStatus"));
    fileStatusLabel_->setVisible(false);
    root->addWidget(fileStatusLabel_);

    resultLabel_ = makeBody(QString());
    resultLabel_->setObjectName(QStringLiteral("t9ResultLabel"));
    resultLabel_->setVisible(false);
    root->addWidget(resultLabel_);

    // ----- 输入与候选 -----
    Panel inputPanel = makePanel(tr("输入与候选"), this);
    inputGroup_ = inputPanel.frame;
    inputGroup_->setObjectName(QStringLiteral("t9InputGroup"));
    QGridLayout *inputGrid = makeRowGrid();
    {
        const SwitchRow row = makeSwitchRow(tr("选词与改词记忆"), tr("记忆选词与改词（xiaobai/learning）"),
                                            inputGroup_);
        learningBox_ = row.box;
        inputGrid->addWidget(row.widget, inputGrid->rowCount(), 0, 1, 2);
    }
    {
        const SwitchRow row = makeSwitchRow(tr("短语组合"), tr("组合常用短语（xiaobai/combine）"), inputGroup_);
        combineBox_ = row.box;
        inputGrid->addWidget(row.widget, inputGrid->rowCount(), 0, 1, 2);
    }
    {
        const SwitchRow row = makeSwitchRow(tr("编码提示"), tr("在候选中显示编码提示（translator/spelling_hints）"),
                                            inputGroup_);
        spellingHintsBox_ = row.box;
        inputGrid->addWidget(row.widget, inputGrid->rowCount(), 0, 1, 2);
    }
    {
        const SwitchRow row = makeSwitchRow(tr("超四字联想"), tr("四字以上联想（custom_phrase/enable_completion）"),
                                            inputGroup_);
        completionBox_ = row.box;
        inputGrid->addWidget(row.widget, inputGrid->rowCount(), 0, 1, 2);
    }
    {
        auto *rowWidget = new QWidget(inputGroup_);
        auto *rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(10);
        auto *label = makeSwitchTitle(tr("每页候选数"), rowWidget);
        pageSizeSpin_ = new Dtk::Widget::DSpinBox(rowWidget);
        pageSizeSpin_->setObjectName(QStringLiteral("t9PageSizeSpin"));
        pageSizeSpin_->setRange(1, 9);
        pageSizeSpin_->setSuffix(tr(" 个"));
        pageSizeSpin_->setAccessibleName(tr("每页候选数"));
        pageSizeSpin_->setToolTip(tr("每页显示的候选数量（default.custom.yaml → menu/page_size）"));
        label->setBuddy(pageSizeSpin_);
        rowLayout->addWidget(label, 1);
        rowLayout->addWidget(pageSizeSpin_, 0, Qt::AlignRight | Qt::AlignVCenter);
        inputGrid->addWidget(rowWidget, inputGrid->rowCount(), 0, 1, 2);
    }
    {
        const SwitchRow row = makeSwitchRow(tr("数字编码提示"),
                                            tr("用数字 1–9 代替拼音显示编码提示（bmzs.txt，无需重新部署）"),
                                            inputGroup_);
        digitCodeBox_ = row.box;
        inputGrid->addWidget(row.widget, inputGrid->rowCount(), 0, 1, 2);
    }
    inputPanel.layout->addLayout(inputGrid);
    root->addWidget(inputGroup_);

    // ----- 表情与联想 -----
    Panel expressionPanel = makePanel(tr("表情与联想"), this);
    expressionGroup_ = expressionPanel.frame;
    expressionGroup_->setObjectName(QStringLiteral("t9ExpressionGroup"));
    QGridLayout *expressionGrid = makeRowGrid();
    {
        const SwitchRow row = makeSwitchRow(tr("emoji 联想"), tr("候选词后联想 emoji（xiaobai/emoji）"),
                                            expressionGroup_);
        emojiBox_ = row.box;
        expressionGrid->addWidget(row.widget, expressionGrid->rowCount(), 0, 1, 2);
    }
    {
        const SwitchRow row = makeSwitchRow(tr("颜文字联想"), tr("候选词后联想颜文字（xiaobai/kaomoji）"),
                                            expressionGroup_);
        kaomojiBox_ = row.box;
        expressionGrid->addWidget(row.widget, expressionGrid->rowCount(), 0, 1, 2);
    }
    expressionPanel.layout->addLayout(expressionGrid);
    root->addWidget(expressionGroup_);

    // ----- 按键行为 -----
    Panel keysPanel = makePanel(tr("按键行为"), this);
    keysGroup_ = keysPanel.frame;
    keysGroup_->setObjectName(QStringLiteral("t9KeysGroup"));
    QGridLayout *keysGrid = makeRowGrid();
    {
        auto *rowWidget = new QWidget(keysGroup_);
        auto *rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(12);
        auto *label = makeSwitchTitle(tr("7 键"), rowWidget);
        delimiterSeparatorRadio_ = new Dtk::Widget::DRadioButton(tr("分隔"), rowWidget);
        delimiterSeparatorRadio_->setObjectName(QStringLiteral("t9DelimiterSeparator"));
        delimiterSeparatorRadio_->setToolTip(tr("7 断开音节（默认，speller/delimiter = \"7\"）"));
        delimiterFilterRadio_ = new Dtk::Widget::DRadioButton(tr("筛选"), rowWidget);
        delimiterFilterRadio_->setObjectName(QStringLiteral("t9DelimiterFilter"));
        delimiterFilterRadio_->setToolTip(tr("7 参与音节筛选（speller/algebra）"));
        delimiterSeparatorRadio_->setChecked(true);
        rowLayout->addWidget(label, 1);
        rowLayout->addWidget(delimiterSeparatorRadio_);
        rowLayout->addWidget(delimiterFilterRadio_);
        keysGrid->addWidget(rowWidget, keysGrid->rowCount(), 0, 1, 2);
    }
    {
        auto *rowWidget = new QWidget(keysGroup_);
        auto *rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(12);
        auto *label = makeSwitchTitle(tr("方向键"), rowWidget);
        arrowCursorRadio_ = new Dtk::Widget::DRadioButton(tr("移动光标"), rowWidget);
        arrowCursorRadio_->setObjectName(QStringLiteral("t9ArrowCursor"));
        arrowCursorRadio_->setToolTip(tr("左右方向键移动光标（默认）"));
        arrowPagingRadio_ = new Dtk::Widget::DRadioButton(tr("候选翻页"), rowWidget);
        arrowPagingRadio_->setObjectName(QStringLiteral("t9ArrowPaging"));
        arrowPagingRadio_->setToolTip(tr("左右方向键翻页（key_binder/bindings）"));
        arrowCursorRadio_->setChecked(true);
        rowLayout->addWidget(label, 1);
        rowLayout->addWidget(arrowCursorRadio_);
        rowLayout->addWidget(arrowPagingRadio_);
        keysGrid->addWidget(rowWidget, keysGrid->rowCount(), 0, 1, 2);
    }
    keysPanel.layout->addLayout(keysGrid);
    root->addWidget(keysGroup_);

    // ----- 模糊音与多一码 -----
    Panel fuzzyPanel = makePanel(tr("模糊音与多一码"), this);
    fuzzyGroup_ = fuzzyPanel.frame;
    fuzzyGroup_->setObjectName(QStringLiteral("t9FuzzyGroup"));
    {
        const SwitchRow row = makeSwitchRow(tr("多一码"), tr("允许输入多于编码位的字符（speller/algebra）"),
                                            fuzzyGroup_);
        duoyimaBox_ = row.box;
        fuzzyPanel.layout->addWidget(row.widget);
    }
    auto *fuzzyDrawer = new Dtk::Widget::DArrowLineDrawer(fuzzyGroup_);
    fuzzyDrawer->setObjectName(QStringLiteral("t9FuzzyDrawer"));
    // DDrawer/DArrowLineDrawer 会把内容宽度固定为自身宽度并计入 sizeHint，
    // 放进滚动页时必须忽略水平 sizeHint，避免撑宽页面裁掉右侧控件。
    // 同时显式使用 AlignLeft：默认 AlignHCenter 在页面宽度变化后不会重算内容 x 偏移，
    // 会把整个抽屉内容（含右侧一列开关）挤出可视区域。
    fuzzyDrawer->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Maximum);
    fuzzyDrawer->setTitle(tr("模糊音（19 组）"));
    auto *fuzzyContent = new QWidget(fuzzyDrawer);
    auto *fuzzyGrid = new QGridLayout(fuzzyContent);
    // 右侧留 2px 给 DDrawer 边框/内容盒，避免最右列控件贴边越界。
    fuzzyGrid->setContentsMargins(0, 4, 2, 4);
    fuzzyGrid->setHorizontalSpacing(20);
    fuzzyGrid->setVerticalSpacing(4);
    fuzzyGrid->setColumnStretch(0, 1);
    fuzzyGrid->setColumnStretch(1, 1);
    const QList<T9FuzzyRule> &rules = t9FuzzyRules();
    for (int i = 0; i < kT9FuzzyRuleCount && i < rules.size(); ++i) {
        const QString ruleLabel = QString::fromUtf8(rules.at(i).label);
        const QString tip = tr("写入规则：%1").arg(QString::fromUtf8(rules.at(i).rule));
        const SwitchRow row = makeSwitchRow(ruleLabel, tip, fuzzyContent);
        row.box->setObjectName(QStringLiteral("t9FuzzyRule%1").arg(i));
        fuzzyBoxes_[static_cast<size_t>(i)] = row.box;
        fuzzyGrid->addWidget(row.widget, i / 2, i % 2);
    }
    fuzzyDrawer->setContent(fuzzyContent, Qt::AlignLeft);
    fuzzyDrawer->setExpand(false);
    fuzzyPanel.layout->addWidget(fuzzyDrawer);
    root->addWidget(fuzzyGroup_);

    // ----- 应用行为 -----
    Panel behaviorPanel = makePanel(tr("应用行为"), this);
    behaviorGroup_ = behaviorPanel.frame;
    behaviorGroup_->setObjectName(QStringLiteral("t9BehaviorGroup"));
    QGridLayout *behaviorGrid = makeRowGrid();
    {
        const SwitchRow row = makeSwitchRow(tr("应用后重新部署 Rime"),
                                            tr("写入后执行 rime_deployer --build"), behaviorGroup_);
        deployBox_ = row.box;
        deployBox_->setChecked(true);
        behaviorGrid->addWidget(row.widget, behaviorGrid->rowCount(), 0, 1, 2);
    }
    {
        const SwitchRow row = makeSwitchRow(tr("应用后重载 fcitx"),
                                            tr("仅在 fcitx 正在运行时重载；部署或重载失败会如实提示"),
                                            behaviorGroup_);
        reloadBox_ = row.box;
        reloadBox_->setChecked(true);
        behaviorGrid->addWidget(row.widget, behaviorGrid->rowCount(), 0, 1, 2);
    }
    behaviorPanel.layout->addLayout(behaviorGrid);
    root->addWidget(behaviorGroup_);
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
        fileStatusLabel_->setVisible(false);
        fileStatusLabel_->setText(QString());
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
    QStringList missing;
    QStringList allLines;
    allLines << tr("用户方案目录：%1").arg(rimeDir);
    for (RequiredFile &file : files) {
        file.exists = QFileInfo::exists(QDir(rimeDir).filePath(file.path));
        if (!file.exists)
            missing << file.path;
        allLines << tr("%1：%2（%3）").arg(file.path, file.exists ? tr("已就绪") : tr("缺失"), file.purpose);
    }
    if (missing.isEmpty()) {
        fileStatusLabel_->setVisible(false);
        fileStatusLabel_->setText(QString());
        fileStatusLabel_->setToolTip(QString());
        return;
    }
    fileStatusLabel_->setText(tr("缺少 %1 个方案文件，请运行部署安装器修复").arg(missing.size()));
    fileStatusLabel_->setToolTip(missing.join(QLatin1Char('\n')) + QLatin1Char('\n') + allLines.join(QLatin1Char('\n')));
    fileStatusLabel_->setVisible(true);
}

void T9SettingsPage::loadFromDisk()
{
    lastLoadOk_ = true;
    lastLoadError_.clear();

    const FcitxFramework framework = environment_.activeFramework;
    if (framework == FcitxFramework::Unknown) {
        setWidgets(T9Settings::defaults());
        setFormEnabled(false);
        fileStatusLabel_->setVisible(false);
        hintLabel_->setText(tr("未识别输入法框架，请安装并启用 fcitx5-rime 或 fcitx-rime。"));
        hintLabel_->setVisible(true);
        lastLoadOk_ = false;
        lastLoadError_ = tr("未识别到受支持的输入法框架（fcitx4 / fcitx5）");
        return;
    }

    SettingsStore store(paths_, framework);
    const SettingsLoadResult loaded = store.load();

    QStringList hints;
    for (const QString &warning : loaded.warnings)
        hints << warning;
    if (!loaded.ok)
        hints << loaded.error;
    lastLoadOk_ = loaded.ok;
    lastLoadError_ = loaded.error;
    hintLabel_->setText(hints.join(QLatin1Char('\n')));
    hintLabel_->setVisible(!hints.isEmpty());

    setWidgets(loaded.ok ? loaded.settings : T9Settings::defaults());
    setFormEnabled(loaded.ok);
    updateSchemeFileStatus();
    if (!loaded.ok)
        showResult(tr("失败：读取设置失败（%1）").arg(loaded.error), false);
}

void T9SettingsPage::applySettings()
{
    if (offline_ || isBusy())
        return;
    if (environment_.activeFramework == FcitxFramework::Unknown) {
        showResult(tr("失败：未识别输入法框架，无法写入设置。"), false);
        return;
    }

    const T9Settings input = settingsFromWidgets();
    T9Settings normalized;
    QString normalizeError;
    if (!SettingsStore::normalize(input, &normalized, &normalizeError)) {
        showResult(tr("失败：设置无效（%1）").arg(normalizeError), false);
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
        showResult(tr("失败：写入设置时发生异常，配置未生效，请重试或手动重启 fcitx。"), false);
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
        showResult(tr("失败：未识别输入法框架，无法写入设置。"), false);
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
        showResult(tr("失败：恢复默认时发生异常，配置未生效，请重试或手动重启 fcitx。"), false);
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
        showResult(tr("成功：已从磁盘重新读取设置。"), true);
    } else {
        showResult(error.isEmpty() ? tr("失败：读取设置失败，请检查用户 Rime 目录。")
                                   : tr("失败：读取设置失败（%1）").arg(error),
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
