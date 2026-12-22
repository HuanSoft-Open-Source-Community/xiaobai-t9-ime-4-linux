// SPDX-License-Identifier: MIT
// RimeCustomPatch 单元测试：安全合并、保留用户内容、schema_list/+ 与错误处理。
#include "test_support.h"

#include "t9linux/rime_patch.h"

using namespace t9;
using namespace t9test;

int main()
{
    Context ctx;

    // ---------- 空文件：创建 patch 块 ----------
    {
        QByteArray merged;
        QString error;
        const QList<RimePatchEntry> entries = {
            RimePatchEntry(QStringLiteral("menu/page_size"), QStringLiteral("9")),
        };
        T9_CHECK(ctx, RimeCustomPatch::merge(QByteArray(), entries, &merged, &error));
        T9_CHECK(ctx, error.isEmpty());
        T9_CHECK_EQ(ctx, merged, QByteArray("patch:\n  menu/page_size: 9\n"));
    }

    // ---------- 空补丁项保持原样 ----------
    {
        const QByteArray existing("other: 1\n");
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::merge(existing, QList<RimePatchEntry>(), &merged, &error));
        T9_CHECK_EQ(ctx, merged, existing);
    }

    // ---------- 保留其它顶层键、注释，替换同名项并追加新项 ----------
    {
        const QByteArray existing(
                "# 用户配置\n"
                "other: 1\n"
                "patch:\n"
                "  # keep\n"
                "  menu/page_size: 5\n"
                "  switcher/hotkeys:\n"
                "    - F4\n");
        const QList<RimePatchEntry> entries = {
            RimePatchEntry(QStringLiteral("menu/page_size"), QStringLiteral("9")),
            RimePatchEntry(QStringLiteral("spaces"), QStringLiteral("true")),
        };
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::merge(existing, entries, &merged, &error));
        T9_CHECK_EQ(ctx, merged, QByteArray(
                "# 用户配置\n"
                "other: 1\n"
                "patch:\n"
                "  # keep\n"
                "  menu/page_size: 9\n"
                "  switcher/hotkeys:\n"
                "    - F4\n"
                "  spaces: true\n"));
    }

    // ---------- 无 patch 时追加到文件末尾 ----------
    {
        const QByteArray existing("config_version: 1\n");
        const QList<RimePatchEntry> entries = {
            RimePatchEntry(QStringLiteral("menu/page_size"), QStringLiteral("9")),
        };
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::merge(existing, entries, &merged, &error));
        T9_CHECK_EQ(ctx, merged, QByteArray("config_version: 1\npatch:\n  menu/page_size: 9\n"));
    }

    // ---------- 内联空映射 patch: {} 转为块写法 ----------
    {
        const QByteArray existing("patch: {}\n");
        const QList<RimePatchEntry> entries = {
            RimePatchEntry(QStringLiteral("a"), QStringLiteral("b")),
        };
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::merge(existing, entries, &merged, &error));
        T9_CHECK_EQ(ctx, merged, QByteArray("patch:\n  a: b\n"));
    }

    // ---------- 空 patch 块后已有其他顶层键：新项插入 patch 块内部 ----------
    {
        const QByteArray existing("patch:\nother: 1\n");
        const QList<RimePatchEntry> entries = {
            RimePatchEntry(QStringLiteral("a"), QStringLiteral("b")),
        };
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::merge(existing, entries, &merged, &error));
        T9_CHECK_EQ(ctx, merged, QByteArray("patch:\n  a: b\nother: 1\n"));
    }

    // ---------- 替换多行值为单行、单行值为多行 ----------
    {
        const QByteArray existing(
                "patch:\n"
                "  schema_list:\n"
                "    - schema: pinyin\n"
                "    - schema: double_pinyin\n"
                "  menu/page_size: 5\n");
        const QList<RimePatchEntry> entries = {
            RimePatchEntry(QStringLiteral("schema_list"), QStringLiteral("- schema: pinyin")),
        };
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::merge(existing, entries, &merged, &error));
        T9_CHECK_EQ(ctx, merged, QByteArray(
                "patch:\n"
                "  schema_list:\n"
                "    - schema: pinyin\n"
                "  menu/page_size: 5\n"));
    }
    {
        const QByteArray existing("patch:\n  key: old\n");
        const QList<RimePatchEntry> entries = {
            RimePatchEntry(QStringLiteral("key"), QStringLiteral("- a\n- b")),
        };
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::merge(existing, entries, &merged, &error));
        T9_CHECK_EQ(ctx, merged, QByteArray("patch:\n  key:\n    - a\n    - b\n"));
    }

    // ---------- 保留 CRLF 与 BOM ----------
    {
        const QByteArray existing = QByteArray("\xEF\xBB\xBF") + "# 注释\r\npatch:\r\n  old: 1\r\n";
        const QList<RimePatchEntry> entries = {
            RimePatchEntry(QStringLiteral("new"), QStringLiteral("2")),
        };
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::merge(existing, entries, &merged, &error));
        T9_CHECK(ctx, merged.startsWith(QByteArray("\xEF\xBB\xBF")));
        T9_CHECK_EQ(ctx, merged.count('\r'), merged.count('\n'));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("  old: 1\r\n  new: 2\r\n"));
    }

    // ---------- removeKeys ----------
    {
        const QByteArray existing(
                "# header\n"
                "patch:\n"
                "  a: b\n"
                "  c:\n"
                "    - x\n"
                "    - y\n"
                "  d: e\n");
        QStringList keys;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::listPatchKeys(existing, &keys, &error));
        T9_CHECK_EQ(ctx, keys.join(QLatin1Char(',')), QStringLiteral("a,c,d"));

        QByteArray removed;
        T9_CHECK(ctx, RimeCustomPatch::removeKeys(existing,
                                                  QStringList() << QStringLiteral("c") << QStringLiteral("a"),
                                                  &removed, &error));
        T9_CHECK_EQ(ctx, removed, QByteArray("# header\npatch:\n  d: e\n"));

        QByteArray removedAll;
        T9_CHECK(ctx, RimeCustomPatch::removeKeys(
                existing, QStringList() << QStringLiteral("a") << QStringLiteral("c") << QStringLiteral("d"),
                &removedAll, &error));
        T9_CHECK_EQ(ctx, removedAll, QByteArray("# header\n"));

        QByteArray removedMissing;
        T9_CHECK(ctx, RimeCustomPatch::removeKeys(existing, QStringList() << QStringLiteral("zzz"),
                                                  &removedMissing, &error));
        T9_CHECK_EQ(ctx, removedMissing, existing);

        QByteArray removedEmpty;
        T9_CHECK(ctx, RimeCustomPatch::removeKeys(QByteArray("patch:\n  a: b\n"),
                                                  QStringList() << QStringLiteral("a"),
                                                  &removedEmpty, &error));
        T9_CHECK_EQ(ctx, removedEmpty, QByteArray());
    }

    // ---------- enableSchema：空文件 ----------
    {
        QByteArray merged;
        bool changed = false;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::enableSchema(QByteArray(), QStringLiteral("xiaobai_simp"),
                                                    &merged, &changed, &error));
        T9_CHECK(ctx, changed);
        T9_CHECK_EQ(ctx, merged, QByteArray("patch:\n  schema_list/+:\n    - schema: xiaobai_simp\n"));
        T9_CHECK(ctx, RimeCustomPatch::containsSchema(merged, QStringLiteral("xiaobai_simp")));
        T9_CHECK(ctx, !RimeCustomPatch::containsSchema(merged, QStringLiteral("pinyin")));

        QByteArray again;
        bool changedAgain = true;
        error.clear();
        T9_CHECK(ctx, RimeCustomPatch::enableSchema(merged, QStringLiteral("xiaobai_simp"),
                                                    &again, &changedAgain, &error));
        T9_CHECK(ctx, !changedAgain);
        T9_CHECK_EQ(ctx, again, merged);
    }

    // ---------- enableSchema：保留已有 schema_list，追加 schema_list/+ ----------
    {
        const QByteArray existing("patch:\n  schema_list:\n    - schema: pinyin\n");
        QByteArray merged;
        bool changed = false;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::enableSchema(existing, QStringLiteral("xiaobai_simp"),
                                                    &merged, &changed, &error));
        T9_CHECK(ctx, changed);
        T9_CHECK_EQ(ctx, merged, QByteArray(
                "patch:\n"
                "  schema_list:\n"
                "    - schema: pinyin\n"
                "  schema_list/+:\n"
                "    - schema: xiaobai_simp\n"));
    }

    // ---------- enableSchema：已有 schema_list/+ 块时追加列表项并保持后续项 ----------
    {
        const QByteArray existing(
                "patch:\n"
                "  menu/page_size: 9\n"
                "  schema_list/+:\n"
                "    - schema: a\n"
                "  switcher/hotkeys:\n"
                "    - F4\n");
        QByteArray merged;
        bool changed = false;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::enableSchema(existing, QStringLiteral("b"),
                                                    &merged, &changed, &error));
        T9_CHECK(ctx, changed);
        T9_CHECK_EQ(ctx, merged, QByteArray(
                "patch:\n"
                "  menu/page_size: 9\n"
                "  schema_list/+:\n"
                "    - schema: a\n"
                "    - schema: b\n"
                "  switcher/hotkeys:\n"
                "    - F4\n"));

        QByteArray again;
        bool changedAgain = true;
        error.clear();
        T9_CHECK(ctx, RimeCustomPatch::enableSchema(merged, QStringLiteral("a"),
                                                    &again, &changedAgain, &error));
        T9_CHECK(ctx, !changedAgain);
        T9_CHECK_EQ(ctx, again, merged);
    }

    // ---------- enableSchema：内联列表 ----------
    {
        const QByteArray existing("patch:\n  schema_list/+: [{schema: a}]\n");
        QByteArray merged;
        bool changed = false;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::enableSchema(existing, QStringLiteral("b"),
                                                    &merged, &changed, &error));
        T9_CHECK(ctx, changed);
        T9_CHECK_EQ(ctx, merged, QByteArray("patch:\n  schema_list/+: [{schema: a}, {schema: b}]\n"));
        T9_CHECK(ctx, RimeCustomPatch::containsSchema(merged, QStringLiteral("a")));
        T9_CHECK(ctx, RimeCustomPatch::containsSchema(merged, QStringLiteral("b")));
    }

    // ---------- enableSchema：错误路径 ----------
    {
        QByteArray merged;
        bool changed = true;
        QString error;
        T9_CHECK(ctx, !RimeCustomPatch::enableSchema(QByteArray(), QStringLiteral("bad id"),
                                                     &merged, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案标识不合法"));
        T9_CHECK(ctx, !changed);

        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::enableSchema(QByteArray(), QStringLiteral("a"),
                                                     nullptr, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("输出参数为空"));

        error.clear();
        changed = true;
        T9_CHECK(ctx, !RimeCustomPatch::enableSchema(QByteArray("patch:\n  schema_list/+: a\n"),
                                                     QStringLiteral("b"), &merged, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("无法安全修改内联写法"));

        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::enableSchema(QByteArray("patch:\n  schema_list/+: [a, b\n"),
                                                     QStringLiteral("c"), &merged, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("缺少右括号"));

        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::enableSchema(QByteArray("patch:\n  schema_list/+:\n    k: v\n"),
                                                     QStringLiteral("c"), &merged, &changed, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不是块列表"));
    }

    // ---------- merge 输入校验 ----------
    {
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, !RimeCustomPatch::merge(QByteArray(), QList<RimePatchEntry>()
                                              << RimePatchEntry(QString(), QStringLiteral("v")),
                                              &merged, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("补丁键不能为空"));

        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::merge(QByteArray(), QList<RimePatchEntry>()
                                              << RimePatchEntry(QStringLiteral("bad key"), QStringLiteral("v")),
                                              &merged, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不安全字符"));

        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::merge(QByteArray(), QList<RimePatchEntry>()
                                              << RimePatchEntry(QStringLiteral("a"), QStringLiteral("1"))
                                              << RimePatchEntry(QStringLiteral("a"), QStringLiteral("2")),
                                              &merged, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("补丁项重复"));

        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::merge(QByteArray(), QList<RimePatchEntry>()
                                              << RimePatchEntry(QStringLiteral("a"), QStringLiteral("# 注释")),
                                              &merged, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不能以注释开头"));

        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::merge(QByteArray(), QList<RimePatchEntry>()
                                              << RimePatchEntry(QStringLiteral("a"), QStringLiteral("|")),
                                              &merged, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("块标量"));

        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::merge(QByteArray(), QList<RimePatchEntry>()
                                              << RimePatchEntry(QStringLiteral("a"), QStringLiteral("\tx")),
                                              &merged, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("制表符"));

        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::merge(QByteArray(), QList<RimePatchEntry>()
                                              << RimePatchEntry(QStringLiteral("a"), QStringLiteral("b")),
                                              nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("输出参数为空"));
    }

    // ---------- 已有文件解析错误 ----------
    {
        struct Bad {
            const char *content;
            const char *needle;
        };
        const QByteArray invalidUtf8 = QByteArray("patch:\n  a: ") + QByteArray::fromHex("ff") + "\n";
        const Bad cases[] = {
            {"patch:\n\tmenu/page_size: 5\n", "制表符"},
            {"patch:\n  just-a-line\n", "无法解析"},
            {"patch:\n  a: 1\npatch:\n  b: 2\n", "多个顶层 patch 键"},
            {"patch: {a: 1}\n", "不支持内联写法"},
            {"patch:\n  - a\n", "必须是映射而不是列表"},
            {"{a: 1}\n", "顶层类型不是映射"},
            {"---\na: 1\n", "不支持 YAML 文档标记"},
            {"patch:\n  a: 1\n  a: 2\n", "patch 中存在重复键"},
            {"patch:\n  a: 1\n    b: 2\n", "已有内联值"},
            {"patch:\n  a: 1\n # 注释\npatch2: 0\n", ""},
        };
        for (const Bad &c : cases) {
            QByteArray merged;
            QString error;
            const bool ok = RimeCustomPatch::merge(QByteArray(c.content),
                                                   QList<RimePatchEntry>()
                                                           << RimePatchEntry(QStringLiteral("x"),
                                                                             QStringLiteral("1")),
                                                   &merged, &error);
            if (c.needle[0] == '\0') {
                T9_CHECK(ctx, ok);
                T9_CHECK_CONTAINS(ctx, merged, QByteArray("patch:\n  a: 1\n"));
                T9_CHECK_CONTAINS(ctx, merged, QByteArray("patch2: 0\n"));
                T9_CHECK_CONTAINS(ctx, merged, QByteArray("  x: 1\n"));
            } else {
                T9_CHECK(ctx, !ok);
                T9_CHECK_CONTAINS(ctx, error, QString::fromUtf8(c.needle));
            }
        }
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, !RimeCustomPatch::merge(invalidUtf8, QList<RimePatchEntry>()
                                              << RimePatchEntry(QStringLiteral("x"), QStringLiteral("1")),
                                              &merged, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("UTF-8"));
    }

    // ---------- 工具函数 ----------
    {
        T9_CHECK(ctx, RimeCustomPatch::isValidSchemaId(QStringLiteral("xiaobai_simp")));
        T9_CHECK(ctx, RimeCustomPatch::isValidSchemaId(QStringLiteral("a.b-c_1")));
        T9_CHECK(ctx, !RimeCustomPatch::isValidSchemaId(QStringLiteral("")));
        T9_CHECK(ctx, !RimeCustomPatch::isValidSchemaId(QStringLiteral("a b")));
        T9_CHECK(ctx, !RimeCustomPatch::isValidSchemaId(QStringLiteral("../x")));
        T9_CHECK_EQ(ctx, RimeCustomPatch::customFileName(QStringLiteral("xiaobai_simp")),
                    QStringLiteral("xiaobai_simp.custom.yaml"));
        T9_CHECK_EQ(ctx, RimeCustomPatch::customFileName(QStringLiteral("default")),
                    QStringLiteral("default.custom.yaml"));
        T9_CHECK_EQ(ctx, RimeCustomPatch::customFileName(QStringLiteral("bad id")), QString());

        const RimePatchEntry e = RimeCustomPatch::schemaListAppendEntry(QStringLiteral("xiaobai_simp"));
        T9_CHECK_EQ(ctx, e.key, QStringLiteral("schema_list/+"));
        T9_CHECK_EQ(ctx, e.valueYaml, QStringLiteral("- schema: xiaobai_simp"));

        QByteArray merged;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::mergeSchemaCustom(
                QByteArray("patch:\n  menu/page_size: 7\n"), QStringLiteral("xiaobai_simp"),
                QList<RimePatchEntry>() << RimePatchEntry(QStringLiteral("menu/page_size"),
                                                           QStringLiteral("9")),
                &merged, &error));
        T9_CHECK_EQ(ctx, merged, QByteArray("patch:\n  menu/page_size: 9\n"));
        T9_CHECK(ctx, !RimeCustomPatch::mergeSchemaCustom(QByteArray(), QStringLiteral("bad id"),
                                                          QList<RimePatchEntry>(), &merged, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案标识不合法"));

        // 注释行与上下文保留：patch 后跟顶层键及注释。
        QByteArray kept;
        T9_CHECK(ctx, RimeCustomPatch::merge(
                QByteArray("patch:\n  a: 1\n# top comment\nother: 2\n"),
                QList<RimePatchEntry>() << RimePatchEntry(QStringLiteral("b"), QStringLiteral("3")),
                &kept, &error));
        T9_CHECK_EQ(ctx, kept, QByteArray("patch:\n  a: 1\n  b: 3\n# top comment\nother: 2\n"));
    }

    return finish(ctx, "tst_rime_patch");
}
