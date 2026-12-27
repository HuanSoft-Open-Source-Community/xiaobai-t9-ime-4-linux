// SPDX-License-Identifier: GPL-3.0-or-later
// 皮肤设置页：浏览/应用 fcitx5 classicui 预设与主题、编辑 8 组图片与主题颜色项、
// 导入导出 .t9skin 与离线预览。
//
// 页面只负责界面与离线预览；所有读写、事务、键级 INI 修补与重载均委托 SkinStore
// （core 库仅写入用户 XDG 目录，见 docs/skin-audit.md §7、§8）。
#pragma once

#include <array>
#include <functional>
#include <memory>

#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

#include "onboard_background.h"
#include "settings_page.h"
#include "skin_store.h"
#include "t9linux/environment.h"
#include "t9linux/framework.h"
#include "t9linux/xdg_paths.h"

class QEvent;
class QPushButton;
class QStandardItemModel;

namespace Dtk {
namespace Widget {
class DComboBox;
class DLabel;
class DLineEdit;
class DListView;
class DSuggestButton;
class DSwitchButton;
class DWarningButton;
} // namespace Widget
} // namespace Dtk

namespace t9 {

/// 皮肤设置页。构造后由外壳调用 setEnvironment() 注入探测结果；
/// 页面据此选择 fcitx5 写入环境，并在不可写时禁用全部写入动作。
class SkinPage : public SettingsPage
{
    Q_DECLARE_TR_FUNCTIONS(SkinPage)

public:
    /// 二次确认（删除/重置/覆盖外部修改）。返回 true 表示确认继续；未设置时弹出 DDialog（默认焦点在取消）。
    using ConfirmHandler = std::function<bool(const QString &title, const QString &message, const QString &confirmText)>;
    /// 路径选择（导入选目录/文件、导出选目录）。directory=true 时选择已存在目录，否则选择文件。
    /// 未设置时使用 DFileDialog，仅用于选择，不直接写盘。返回空字符串表示取消。
    using PathChooser = std::function<QString(bool directory, const QString &title, const QString &startDir,
                                              const QString &nameFilter)>;

    explicit SkinPage(const XdgPaths &paths, bool offline = false, QWidget *parent = nullptr);
    ~SkinPage() override;

    /// 外壳探测到新环境后调用：activeFramework 变化时重建 SkinStore（保留注入的重载处理），随后重新读取。
    void setEnvironment(const Environment &environment) override;
    /// 重新读取主题库、classicui.conf 绑定与当前选中主题（会丢弃未保存的编辑）。
    void refresh() override;

    bool isOffline() const { return offline_; }
    /// 非离线且核心库未报告写入阻断（框架不对、状态损坏等）时才允许写入。
    bool isWritable() const { return !offline_ && library_.writable; }

    void setConfirmHandler(ConfirmHandler handler) { confirmHandler_ = std::move(handler); }
    void setPathChooser(PathChooser chooser) { pathChooser_ = std::move(chooser); }
    /// 注入重载处理（测试/集成用），由内部 SkinStore 转发给 fcitx5 D-Bus。
    void setReloadHandler(SkinReloadHandler handler);

    // 只读访问器（外壳集成与离屏测试观察用）
    const SkinLibrary &library() const { return library_; }
    QString selectedThemeId() const { return selectedId_; }
    bool selectedIsPreset() const { return selectedKind_ == SelectionKind::Preset; }
    /// 当前受管主题草稿相对读取时是否有未保存修改。
    bool isDirty() const { return dirty_; }
    /// 当前草稿（受管主题为可编辑草稿；预设/只读主题为只读预览数据）。
    const SkinDraft &currentDraft() const { return draft_; }
    /// 当前离线预览图（内存渲染；无可用主题时为空）。
    QImage previewImage() const { return previewImage_; }
    /// 最近一次预览提示（例如自定义 PNG 未选择）；空表示无错误。
    QString previewError() const { return previewError_; }
    /// 最近一次读取的软键盘背景（Onboard）状态（独立于 fcitx5 皮肤库）。
    const OnboardBackgroundStatus &onboardStatus() const { return onboardStatus_; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class SelectionKind { None, Preset, Theme };
    struct RowRef {
        SelectionKind kind = SelectionKind::None;
        QString id;
    };

    // 界面构建与刷新
    void setupUi();
    void rebuildList();
    void syncListItemSize();
    void selectRow(int row);
    bool selectById(SelectionKind kind, const QString &id);
    bool loadSelectionData(const RowRef &ref);
    void updateSummary();
    void updateSelectionDetails();
    void updateRoleEditors();
    void updateActionStates();
    void updatePreview();
    void showResult(const QString &text, bool ok);
    void emitMessage(const QString &text, bool ok);

    // 颜色编辑（fcitx5 classicui 主题颜色项，随草稿一起保存/重置）
    void updateColorEditors();
    void updateColorState();
    void onColorTextChanged(int index, const QString &text);
    void chooseColor(int index);
    void resetColor(int index);
    void resetAllColors();
    bool applyColorValue(int index, const QString &text, bool updateText);
    void setColorEditText(int index, const QString &text);
    QString colorDisplayName(int index) const;
    bool colorDirty(int index) const;

    // 软键盘背景（Onboard，独立于 fcitx5 皮肤与皮肤库写入条件）
    void refreshOnboard();
    void updateOnboardActions();
    void chooseOnboardPng();
    void clearOnboardBackground();

    // 选择与草稿辅助
    const SkinThemeEntry *selectedEntry() const;
    QString selectionDisplayName() const;
    QString roleDisplayName(int role) const;
    QString modeDisplayName(SkinImageMode mode) const;
    QString roleImageState(int role) const;
    bool canEditNow() const;
    bool draftDirty() const;
    bool roleDirty(int role) const;

    // 写操作（全部经 SkinStore）
    SkinOperationResult executeOperation(const QString &title,
                                         const std::function<SkinOperationResult(bool)> &operation,
                                         const QString &extraWarning = QString());
    void applySelected();
    void copySelected();
    void deleteSelected();
    void resetSelected();
    void importTheme();
    void exportSelected();
    void saveEdited();
    void chooseRolePng(int role);
    void resetRole(int role);
    void onRoleModeChanged(int role, int comboIndex);
    bool confirmDanger(const QString &title, const QString &message, const QString &confirmText);
    bool confirmExternalConflict(const QString &title, const QString &error);
    QString choosePath(bool directory, const QString &title, const QString &startDir, const QString &nameFilter);
    QString formatResult(const QString &title, const SkinOperationResult &result) const;

    // 离线预览（仅内存渲染，不写盘、不调用 D-Bus）
    QImage renderPreviewImage(const SkinDraft &draft, const QString &themeDir, QString *error) const;

    XdgPaths paths_;
    bool offline_ = false;
    Environment environment_;
    FcitxFramework framework_ = FcitxFramework::Fcitx5;
    std::unique_ptr<SkinStore> store_;
    bool hasReloadHandler_ = false;
    SkinReloadHandler reloadHandler_;
    ConfirmHandler confirmHandler_;
    PathChooser pathChooser_;
    OnboardBackground background_;

    SkinLibrary library_;
    SelectionKind selectedKind_ = SelectionKind::None;
    QString selectedId_;
    int selectedRow_ = -1;

    SkinDraft draft_;
    SkinDraft loadedDraft_;
    QString themeDir_;
    QString selectionError_;
    QStringList selectionWarnings_;
    bool editing_ = false;
    bool dirty_ = false;
    QImage previewImage_;
    QString previewError_;
    QList<RowRef> rows_;

    // 头部与主题列表
    Dtk::Widget::DLabel *heading_ = nullptr;
    Dtk::Widget::DLabel *offlineNote_ = nullptr;
    Dtk::Widget::DLabel *summaryLabel_ = nullptr;
    Dtk::Widget::DLabel *blockerNote_ = nullptr;
    Dtk::Widget::DLabel *externalNote_ = nullptr;
    Dtk::Widget::DListView *list_ = nullptr;
    Dtk::Widget::DLabel *infoLabel_ = nullptr;
    Dtk::Widget::DSuggestButton *applyBtn_ = nullptr;
    Dtk::Widget::DLabel *pairLabel_ = nullptr;
    Dtk::Widget::DSwitchButton *pairCheck_ = nullptr;
    QPushButton *copyBtn_ = nullptr;
    QPushButton *importBtn_ = nullptr;
    QPushButton *exportBtn_ = nullptr;
    QPushButton *resetBtn_ = nullptr;
    Dtk::Widget::DWarningButton *deleteBtn_ = nullptr;
    QPushButton *reloadBtn_ = nullptr;

    // 图片组编辑
    Dtk::Widget::DLabel *editNote_ = nullptr;
    std::array<Dtk::Widget::DComboBox *, kSkinImageRoleCount> roleMode_{};
    std::array<QPushButton *, kSkinImageRoleCount> rolePngBtn_{};
    std::array<QPushButton *, kSkinImageRoleCount> roleResetBtn_{};
    std::array<Dtk::Widget::DLabel *, kSkinImageRoleCount> roleState_{};
    Dtk::Widget::DLabel *saveApplyLabel_ = nullptr;
    Dtk::Widget::DSwitchButton *saveApplyCheck_ = nullptr;
    Dtk::Widget::DSuggestButton *saveBtn_ = nullptr;

    // 颜色编辑
    QList<Dtk::Widget::DLineEdit *> colorEdits_;
    QList<QPushButton *> colorSwatchBtns_;
    QList<QPushButton *> colorResetBtns_;
    QPushButton *colorResetAllBtn_ = nullptr;
    Dtk::Widget::DLabel *colorError_ = nullptr;
    QStringList invalidColorKeys_;

    // 离线预览与结果
    Dtk::Widget::DLabel *previewNote_ = nullptr;
    Dtk::Widget::DLabel *previewLabel_ = nullptr;
    Dtk::Widget::DLabel *resultLabel_ = nullptr;

    // 软键盘背景
    Dtk::Widget::DLabel *onboardNote_ = nullptr;
    Dtk::Widget::DLabel *onboardStatusLabel_ = nullptr;
    Dtk::Widget::DLabel *onboardPreview_ = nullptr;
    QPushButton *onboardChooseBtn_ = nullptr;
    QPushButton *onboardClearBtn_ = nullptr;
    OnboardBackgroundStatus onboardStatus_;
};

} // namespace t9
