// SPDX-License-Identifier: GPL-3.0-or-later
// 快捷短语词库：读取/写入用户 Rime 目录中的 dicts/xiaobai_quick_phrase.dict.yaml。
//
// 词库格式与早期快捷短语面板一致：保留 #quick phrase 标记及之前内容，之后按槽位写入
// `<短语>\t766<1..9>`。所有写入仅发生在用户 XDG 目录，经 FileTransaction 事务化提交。
#pragma once

#include <array>

#include <QByteArray>
#include <QCoreApplication>
#include <QString>
#include <QStringList>

#include "t9linux/framework.h"
#include "t9linux/xdg_paths.h"

namespace t9 {

constexpr int kQuickPhraseSlotCount = 9;

struct QuickPhrases {
    std::array<QString, kQuickPhraseSlotCount> entries{};

    bool operator==(const QuickPhrases &other) const { return entries == other.entries; }
    bool operator!=(const QuickPhrases &other) const { return !(*this == other); }
};

struct QuickPhraseLoadResult {
    bool ok = true;
    bool exists = false;
    QuickPhrases phrases;
    QString path;
    QStringList warnings;
    QString error;
};

struct QuickPhraseSaveResult {
    bool ok = false;
    bool changed = false;
    QString path;
    QString error;
    QStringList warnings;
    QStringList changedPaths;
};

class QuickPhraseStore {
    Q_DECLARE_TR_FUNCTIONS(QuickPhraseStore)

public:
    QuickPhraseStore(const XdgPaths &paths, FcitxFramework framework);

    FcitxFramework framework() const { return framework_; }
    bool isAvailable() const { return framework_ != FcitxFramework::Unknown; }
    static QString relativePath() { return QStringLiteral("dicts/xiaobai_quick_phrase.dict.yaml"); }
    /// 完整词库路径；未识别输入法框架时返回空字符串。
    QString filePath() const;

    QuickPhraseLoadResult load() const;
    QuickPhraseSaveResult save(const QuickPhrases &phrases,
                               const QString &transactionLabel = QStringLiteral("t9-quick-phrase")) const;

    /// 校验并规范化 9 条短语：去除首尾空白；禁止控制字符（制表符/换行）与 # 开头。
    static bool normalize(const QuickPhrases &input, QuickPhrases *normalized,
                          QString *error = nullptr);

    /// 生成词库模板内容（空槽位，仅含 YAML 头与 #quick phrase 标记）。
    static QByteArray templateContent();

    /// 基于已有内容（或模板）生成写盘内容；已有内容缺少 #quick phrase 标记时返回空并设置错误。
    static QByteArray buildContent(const QByteArray &existing, bool exists,
                                   const QuickPhrases &phrases, QString *error = nullptr);

private:
    XdgPaths paths_;
    FcitxFramework framework_;
};

} // namespace t9
