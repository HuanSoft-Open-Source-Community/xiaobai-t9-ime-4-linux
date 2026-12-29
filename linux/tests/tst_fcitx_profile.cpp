// SPDX-License-Identifier: GPL-3.0-or-later
// FcitxProfile 单元测试：fcitx5 分组 profile 与 fcitx4 [Profile] 的启用/默认/幂等/保留行为。
#include "test_support.h"

#include "t9linux/profile_merge.h"

using namespace t9;
using namespace t9test;

namespace {

const char *const kFcitx5Existing =
        "[Groups/0]\n"
        "Name=Default\n"
        "Default Layout=us\n"
        "DefaultIM=pinyin\n"
        "\n"
        "[Groups/0/Items/0]\n"
        "Name=keyboard-us\n"
        "Layout=\n"
        "\n"
        "[Groups/0/Items/1]\n"
        "Name=pinyin\n"
        "Layout=\n"
        "\n"
        "[GroupOrder]\n"
        "0=Default\n";

} // namespace

int main()
{
    Context ctx;

    // ---------- fcitx5：空 profile ----------
    {
        QByteArray merged;
        bool changed = false;
        QString error;
        const bool ok = FcitxProfile::enableInputMethod(QByteArray(), FcitxFramework::Fcitx5,
                                                        QStringLiteral("rime"), true, &merged,
                                                        &changed, &error);
        T9_CHECK(ctx, ok);
        T9_CHECK(ctx, error.isEmpty());
        T9_CHECK(ctx, changed);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[Groups/0]"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("Name=Default"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("Default Layout=us"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("DefaultIM=rime"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[GroupOrder]"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("0=Default"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[Groups/0/Items/0]"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("Name=rime"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("Layout=\n"));
        T9_CHECK(ctx, merged.endsWith('\n'));
        T9_CHECK(ctx, FcitxProfile::containsInputMethod(merged, FcitxFramework::Fcitx5, QStringLiteral("rime")));
        T9_CHECK(ctx, FcitxProfile::isInputMethodEnabled(merged, FcitxFramework::Fcitx5, QStringLiteral("rime")));
        T9_CHECK_EQ(ctx, FcitxProfile::defaultInputMethod(merged, FcitxFramework::Fcitx5), QStringLiteral("rime"));

        // 幂等：再次启用不改动任何字节。
        QByteArray again;
        bool changedAgain = true;
        T9_CHECK(ctx, FcitxProfile::enableInputMethod(merged, FcitxFramework::Fcitx5,
                                                      QStringLiteral("rime"), true, &again,
                                                      &changedAgain, &error));
        T9_CHECK(ctx, !changedAgain);
        T9_CHECK_EQ(ctx, again, merged);
    }

    // ---------- fcitx5：已有用户 profile，启用并设为默认，保留其他输入法和注释 ----------
    {
        QByteArray existing = QByteArray("# user comment\n") + QByteArray(kFcitx5Existing);
        QByteArray merged;
        bool changed = false;
        QString error;
        const bool ok = FcitxProfile::enableInputMethod(existing, FcitxFramework::Fcitx5,
                                                        QStringLiteral("rime"), true, &merged,
                                                        &changed, &error);
        T9_CHECK(ctx, ok);
        T9_CHECK(ctx, changed);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("# user comment\n"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("DefaultIM=rime"));
        T9_CHECK_NOT_CONTAINS(ctx, merged, QByteArray("DefaultIM=pinyin"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("Name=keyboard-us"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("Name=pinyin"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[GroupOrder]\n0=Default"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[Groups/0/Items/2]\nName=rime\nLayout="));
        T9_CHECK_EQ(ctx, FcitxProfile::defaultInputMethod(merged, FcitxFramework::Fcitx5), QStringLiteral("rime"));
        T9_CHECK_EQ(ctx, merged.count("Name=rime"), 1);

        QByteArray again;
        bool changedAgain = true;
        T9_CHECK(ctx, FcitxProfile::enableInputMethod(merged, FcitxFramework::Fcitx5,
                                                      QStringLiteral("rime"), true, &again,
                                                      &changedAgain, &error));
        T9_CHECK(ctx, !changedAgain);
        T9_CHECK_EQ(ctx, again, merged);
    }

    // ---------- fcitx5：makeDefault=false 且已有 DefaultIM 时保留默认输入法 ----------
    {
        QByteArray merged;
        bool changed = false;
        QString error;
        const bool ok = FcitxProfile::enableInputMethod(QByteArray(kFcitx5Existing),
                                                        FcitxFramework::Fcitx5, QStringLiteral("rime"),
                                                        false, &merged, &changed, &error);
        T9_CHECK(ctx, ok);
        T9_CHECK(ctx, changed);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("DefaultIM=pinyin"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("Name=rime"));
        T9_CHECK_EQ(ctx, FcitxProfile::defaultInputMethod(merged, FcitxFramework::Fcitx5), QStringLiteral("pinyin"));
        T9_CHECK(ctx, FcitxProfile::containsInputMethod(merged, FcitxFramework::Fcitx5, QStringLiteral("rime")));
    }

    // ---------- fcitx5：缺少 DefaultIM 时即使 makeDefault=false 也补齐 ----------
    {
        const QByteArray existing("[Groups/0]\nName=Default\nDefault Layout=us\n\n"
                                  "[Groups/0/Items/0]\nName=keyboard-us\nLayout=\n\n"
                                  "[GroupOrder]\n0=Default\n");
        QByteArray merged;
        bool changed = false;
        QString error;
        const bool ok = FcitxProfile::enableInputMethod(existing, FcitxFramework::Fcitx5,
                                                        QStringLiteral("rime"), false, &merged,
                                                        &changed, &error);
        T9_CHECK(ctx, ok);
        T9_CHECK(ctx, changed);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("DefaultIM=rime"));
        T9_CHECK_EQ(ctx, FcitxProfile::defaultInputMethod(merged, FcitxFramework::Fcitx5), QStringLiteral("rime"));
    }

    // ---------- fcitx5：GroupOrder 指向自定义命名分组 ----------
    {
        const QByteArray existing("[Groups/0]\nName=Custom\nDefault Layout=us\n\n"
                                  "[Groups/0/Items/0]\nName=keyboard-us\nLayout=\n\n"
                                  "[GroupOrder]\n0=Custom\n");
        QByteArray merged;
        bool changed = false;
        QString error;
        const bool ok = FcitxProfile::enableInputMethod(existing, FcitxFramework::Fcitx5,
                                                        QStringLiteral("rime"), true, &merged,
                                                        &changed, &error);
        T9_CHECK(ctx, ok);
        T9_CHECK(ctx, changed);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("Name=Custom"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[GroupOrder]\n0=Custom"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("DefaultIM=rime"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[Groups/0/Items/1]\nName=rime\nLayout="));
        T9_CHECK_NOT_CONTAINS(ctx, merged, QByteArray("Name=Default"));
        T9_CHECK_EQ(ctx, FcitxProfile::defaultInputMethod(merged, FcitxFramework::Fcitx5), QStringLiteral("rime"));
    }

    // ---------- fcitx5：仅 GroupOrder 声明分组名时自动创建同名分组且不重复登记 ----------
    {
        const QByteArray existing("[GroupOrder]\n0=Foo\n");
        QByteArray merged;
        bool changed = false;
        QString error;
        const bool ok = FcitxProfile::enableInputMethod(existing, FcitxFramework::Fcitx5,
                                                        QStringLiteral("rime"), true, &merged,
                                                        &changed, &error);
        T9_CHECK(ctx, ok);
        T9_CHECK(ctx, changed);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[Groups/0]\nName=Foo\nDefault Layout=us\nDefaultIM=rime"));
        T9_CHECK_EQ(ctx, merged.count("0=Foo"), 1);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[Groups/0/Items/0]\nName=rime\nLayout="));
    }

    // ---------- fcitx5：保留 CRLF 行尾 ----------
    {
        const QByteArray existing("[Groups/0]\r\nName=Default\r\nDefault Layout=us\r\n\r\n"
                                  "[Groups/0/Items/0]\r\nName=keyboard-us\r\nLayout=\r\n");
        QByteArray merged;
        bool changed = false;
        QString error;
        const bool ok = FcitxProfile::enableInputMethod(existing, FcitxFramework::Fcitx5,
                                                        QStringLiteral("rime"), false, &merged,
                                                        &changed, &error);
        T9_CHECK(ctx, ok);
        T9_CHECK(ctx, changed);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("Name=rime\r\nLayout=\r\n"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("DefaultIM=rime\r\n"));
        T9_CHECK_EQ(ctx, merged.count('\r'), merged.count('\n'));
        T9_CHECK(ctx, merged.count('\r') >= 5);
    }

    // ---------- fcitx5：已启用且不改默认时不改写 ----------
    {
        const QByteArray existing = QByteArray(kFcitx5Existing) + "\n"
                "[Groups/0/Items/2]\nName=rime\nLayout=\n";
        QByteArray merged;
        bool changed = true;
        QString error;
        const bool ok = FcitxProfile::enableInputMethod(existing, FcitxFramework::Fcitx5,
                                                        QStringLiteral("rime"), false, &merged,
                                                        &changed, &error);
        T9_CHECK(ctx, ok);
        T9_CHECK(ctx, !changed);
        T9_CHECK_EQ(ctx, merged, existing);
        T9_CHECK_EQ(ctx, FcitxProfile::defaultInputMethod(existing, FcitxFramework::Fcitx5), QStringLiteral("pinyin"));
    }

    // ---------- fcitx5：错误输入 ----------
    {
        QByteArray merged;
        bool changed = true;
        QString error;
        T9_CHECK(ctx, !FcitxProfile::enableInputMethod(QByteArray("[Groups/0]\nthis line is bad\n"),
                                                       FcitxFramework::Fcitx5, QStringLiteral("rime"),
                                                       true, &merged, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("无法解析"));
        T9_CHECK(ctx, !changed);
        T9_CHECK_EQ(ctx, merged, QByteArray());

        error.clear();
        T9_CHECK(ctx, !FcitxProfile::enableInputMethod(QByteArray("[broken\n"), FcitxFramework::Fcitx5,
                                                       QStringLiteral("rime"), true, &merged, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("节名不合法"));

        error.clear();
        const QByteArray invalidUtf8 = QByteArray::fromHex("5b47726f7570732f305d0afffe0a");
        T9_CHECK(ctx, !FcitxProfile::enableInputMethod(invalidUtf8, FcitxFramework::Fcitx5,
                                                       QStringLiteral("rime"), true, &merged, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("UTF-8"));

        error.clear();
        T9_CHECK(ctx, !FcitxProfile::enableInputMethod(QByteArray(kFcitx5Existing), FcitxFramework::Fcitx5,
                                                       QStringLiteral("bad name"), true, &merged, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("输入法标识不合法"));

        error.clear();
        T9_CHECK(ctx, !FcitxProfile::enableInputMethod(QByteArray(kFcitx5Existing), FcitxFramework::Fcitx5,
                                                       QStringLiteral("rime"), true, nullptr, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("输出参数为空"));

        error.clear();
        T9_CHECK(ctx, !FcitxProfile::enableInputMethod(QByteArray(kFcitx5Existing), FcitxFramework::Unknown,
                                                       QStringLiteral("rime"), true, &merged, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未指定输入法框架"));

        T9_CHECK(ctx, !FcitxProfile::containsInputMethod(QByteArray("[Groups/0]\nbad\n"), FcitxFramework::Fcitx5,
                                                         QStringLiteral("rime")));
        T9_CHECK(ctx, !FcitxProfile::isInputMethodEnabled(QByteArray(kFcitx5Existing), FcitxFramework::Fcitx5,
                                                          QStringLiteral("rime")));
        T9_CHECK_EQ(ctx, FcitxProfile::defaultInputMethod(QByteArray(kFcitx5Existing), FcitxFramework::Unknown),
                    QString());
        T9_CHECK_EQ(ctx, FcitxProfile::defaultInputMethod(QByteArray(kFcitx5Existing), FcitxFramework::Fcitx4),
                    QString());
    }

    // ---------- fcitx4：空 profile（真实 EnabledIMList + IMName 格式） ----------
    {
        QByteArray merged;
        bool changed = false;
        QString error;
        const bool ok = FcitxProfile::enableInputMethod(QByteArray(), FcitxFramework::Fcitx4,
                                                        QStringLiteral("rime"), true, &merged,
                                                        &changed, &error);
        T9_CHECK(ctx, ok);
        T9_CHECK(ctx, changed);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[Profile]\n"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("EnabledIMList=rime:True\n"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("IMName=rime\n"));
        T9_CHECK(ctx, FcitxProfile::containsInputMethod(merged, FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK(ctx, FcitxProfile::isInputMethodEnabled(merged, FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK_EQ(ctx, FcitxProfile::defaultInputMethod(merged, FcitxFramework::Fcitx4), QString());

        QByteArray again;
        bool changedAgain = true;
        error.clear();
        T9_CHECK(ctx, FcitxProfile::enableInputMethod(merged, FcitxFramework::Fcitx4,
                                                      QStringLiteral("rime"), true, &again,
                                                      &changedAgain, &error));
        T9_CHECK(ctx, !changedAgain);
        T9_CHECK_EQ(ctx, again, merged);
    }

    // ---------- fcitx4：更新禁用项、追加新项、保留其他输入法与注释 ----------
    {
        const QByteArray existing("# user comment\n"
                                  "[Profile]\n"
                                  "IMName=fcitx-keyboard-cn\n"
                                  "EnabledIMList=fcitx-keyboard-cn:True,pinyin:True,rime:False,sogou:False\n");
        QByteArray merged;
        bool changed = false;
        QString error;
        const bool ok = FcitxProfile::enableInputMethod(existing, FcitxFramework::Fcitx4,
                                                        QStringLiteral("rime"), true, &merged,
                                                        &changed, &error);
        T9_CHECK(ctx, ok);
        T9_CHECK(ctx, changed);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("# user comment\n"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("IMName=rime\n"));
        T9_CHECK_CONTAINS(ctx, merged,
                          QByteArray("EnabledIMList=fcitx-keyboard-cn:True,pinyin:True,rime:True,sogou:False\n"));
        T9_CHECK(ctx, FcitxProfile::containsInputMethod(merged, FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK(ctx, FcitxProfile::isInputMethodEnabled(merged, FcitxFramework::Fcitx4, QStringLiteral("rime")));

        // 新输入法应追加到 EnabledIMList 末尾。
        const QByteArray more("[Profile]\nEnabledIMList=fcitx-keyboard-cn:True,pinyin:True\n");
        QByteArray appended;
        bool appendedChanged = false;
        error.clear();
        T9_CHECK(ctx, FcitxProfile::enableInputMethod(more, FcitxFramework::Fcitx4,
                                                      QStringLiteral("rime"), false, &appended,
                                                      &appendedChanged, &error));
        T9_CHECK(ctx, appendedChanged);
        T9_CHECK_CONTAINS(ctx, appended,
                          QByteArray("EnabledIMList=fcitx-keyboard-cn:True,pinyin:True,rime:True\n"));
        T9_CHECK_NOT_CONTAINS(ctx, appended, QByteArray("IMName="));

        QByteArray again;
        bool changedAgain = true;
        error.clear();
        T9_CHECK(ctx, FcitxProfile::enableInputMethod(merged, FcitxFramework::Fcitx4,
                                                      QStringLiteral("rime"), true, &again,
                                                      &changedAgain, &error));
        T9_CHECK(ctx, !changedAgain);
        T9_CHECK_EQ(ctx, again, merged);
    }

    // ---------- fcitx4：追加到已有其他节的 profile ----------
    {
        const QByteArray existing("[General]\nfoo=bar\n");
        QByteArray merged;
        bool changed = false;
        QString error;
        T9_CHECK(ctx, FcitxProfile::enableInputMethod(existing, FcitxFramework::Fcitx4,
                                                      QStringLiteral("rime"), false, &merged,
                                                      &changed, &error));
        T9_CHECK(ctx, changed);
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[General]\nfoo=bar\n"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("[Profile]\nEnabledIMList=rime:True\n"));
    }

    // ---------- fcitx4：EnabledIMList 禁用值判定与存在性 ----------
    {
        T9_CHECK(ctx, FcitxProfile::containsInputMethod(
                QByteArray("[Profile]\nEnabledIMList=fcitx-keyboard-cn:True,rime:False\n"),
                FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK(ctx, !FcitxProfile::isInputMethodEnabled(
                QByteArray("[Profile]\nEnabledIMList=fcitx-keyboard-cn:True,rime:False\n"),
                FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK(ctx, !FcitxProfile::isInputMethodEnabled(
                QByteArray("[Profile]\nEnabledIMList=rime:0\n"),
                FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK(ctx, !FcitxProfile::isInputMethodEnabled(
                QByteArray("[Profile]\nEnabledIMList=rime:OFF\n"),
                FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK(ctx, !FcitxProfile::isInputMethodEnabled(
                QByteArray("[Profile]\nEnabledIMList=rime:no\n"),
                FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK(ctx, FcitxProfile::isInputMethodEnabled(
                QByteArray("[Profile]\nEnabledIMList=rime:True\n"),
                FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK(ctx, FcitxProfile::isInputMethodEnabled(
                QByteArray("[Profile]\nEnabledIMList=rime:yes\n"),
                FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK(ctx, !FcitxProfile::containsInputMethod(QByteArray("[Other]\nEnabledIMList=rime:True\n"),
                                                         FcitxFramework::Fcitx4, QStringLiteral("rime")));
        T9_CHECK(ctx, !FcitxProfile::containsInputMethod(QByteArray(), FcitxFramework::Fcitx4,
                                                         QStringLiteral("rime")));

        QByteArray merged;
        bool changed = false;
        QString error;
        T9_CHECK(ctx, !FcitxProfile::enableInputMethod(QByteArray("[Profile]\nbad\n"),
                                                       FcitxFramework::Fcitx4, QStringLiteral("rime"),
                                                       true, &merged, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("无法解析"));
    }

    return finish(ctx, "tst_fcitx_profile");
}
