// SPDX-License-Identifier: GPL-3.0-or-later
// RimeCustomPatch 单元测试：安全合并、保留用户内容、schema_list/+ 与错误处理。
#include "test_support.h"

#include <QDir>
#include <QFile>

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

    // ---------- parseSchemaList：共享 default.yaml 只读解析 ----------
    {
        QStringList ids;
        QString error;
        // 块列表（UOS 20 真实清单形式）
        T9_CHECK(ctx, RimeCustomPatch::parseSchemaList(
                QByteArray("schema_list:\n"
                           "    - schema: luna_pinyin\n"
                           "    - schema: stroke\n"),
                &ids, &error));
        T9_CHECK(ctx, error.isEmpty());
        T9_CHECK_EQ(ctx, ids.join(QLatin1Char(',')), QStringLiteral("luna_pinyin,stroke"));

        // 裸项与注释/空行
        T9_CHECK(ctx, RimeCustomPatch::parseSchemaList(
                QByteArray("schema_list:\n"
                           "  # 注释\n"
                           "  - luna_pinyin\n"
                           "\n"
                           "  - schema: stroke\n"),
                &ids, &error));
        T9_CHECK_EQ(ctx, ids.join(QLatin1Char(',')), QStringLiteral("luna_pinyin,stroke"));

        // 内联列表
        T9_CHECK(ctx, RimeCustomPatch::parseSchemaList(
                QByteArray("schema_list: [luna_pinyin, {schema: stroke}]\n"), &ids, &error));
        T9_CHECK_EQ(ctx, ids.join(QLatin1Char(',')), QStringLiteral("luna_pinyin,stroke"));

        // 重复定义与非法结构报错
        T9_CHECK(ctx, !RimeCustomPatch::parseSchemaList(
                QByteArray("schema_list: [a]\nschema_list: [b]\n"), &ids, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("重复定义"));
        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::parseSchemaList(
                QByteArray("schema_list: 5\n"), &ids, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("既不是内联列表也不是块列表"));
        error.clear();
        // 无 schema_list 键：空列表、成功（default.yaml 存在但无清单的场景）
        T9_CHECK(ctx, RimeCustomPatch::parseSchemaList(
                QByteArray("menu:\n  page_size: 9\n"), &ids, &error));
        T9_CHECK(ctx, ids.isEmpty());

        // 非法 id 报错
        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::parseSchemaList(
                QByteArray("schema_list:\n  - schema: \"a b\"\n"), &ids, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案标识不合法"));

        // 输出参数为空
        T9_CHECK(ctx, !RimeCustomPatch::parseSchemaList(QByteArray("schema_list: [a]\n"), nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("输出参数为空"));
    }

    // ---------- analyzeSharedSchemaList：真实 UOS 20 缺失清单场景 ----------
    {
        // 无共享目录/无 default.yaml
        const RimeSchemaListAnalysis none = RimeCustomPatch::analyzeSharedSchemaList({QStringList()});
        T9_CHECK(ctx, !none.parsed);
        T9_CHECK_CONTAINS(ctx, none.error, QStringLiteral("未找到共享 default.yaml"));

        const QString dir = testRoot(QStringLiteral("tst_rime_patch_analyze")) + "/rime-data";
        T9_CHECK(ctx, QDir().mkpath(dir));
        // UOS 20 真实共享清单：8 项列出，仅 luna_pinyin 与 stroke 有文件。
        T9_CHECK(ctx, writeFile(dir + "/default.yaml",
                QByteArray("schema_list:\n"
                           "    - schema: luna_pinyin\n"
                           "    - schema: luna_pinyin_simp\n"
                           "    - schema: luna_pinyin_fluency\n"
                           "    - schema: bopomofo\n"
                           "    - schema: bopomofo_tw\n"
                           "    - schema: cangjie5\n"
                           "    - schema: stroke\n"
                           "    - schema: terra_pinyin\n")));
        T9_CHECK(ctx, writeFile(dir + "/luna_pinyin.schema.yaml", QByteArray("schema:\n  schema_id: luna_pinyin\n")));
        T9_CHECK(ctx, writeFile(dir + "/stroke.schema.yaml", QByteArray("schema:\n  schema_id: stroke\n")));

        const RimeSchemaListAnalysis uos = RimeCustomPatch::analyzeSharedSchemaList({dir});
        T9_CHECK(ctx, uos.parsed);
        T9_CHECK(ctx, uos.error.isEmpty());
        T9_CHECK_EQ(ctx, uos.listedSchemas.join(QLatin1Char(',')),
                    QStringLiteral("luna_pinyin,luna_pinyin_simp,luna_pinyin_fluency,bopomofo,"
                                   "bopomofo_tw,cangjie5,stroke,terra_pinyin"));
        T9_CHECK_EQ(ctx, uos.availableSchemas.join(QLatin1Char(',')), QStringLiteral("luna_pinyin,stroke"));
        T9_CHECK_EQ(ctx, uos.missingSchemas.join(QLatin1Char(',')),
                    QStringLiteral("luna_pinyin_simp,luna_pinyin_fluency,bopomofo,bopomofo_tw,cangjie5,terra_pinyin"));

        // 共享目录不可解析：parsed=false 且给出原因。
        T9_CHECK(ctx, writeFile(dir + "/default.yaml", QByteArray("schema_list: [a\n")));
        const RimeSchemaListAnalysis bad = RimeCustomPatch::analyzeSharedSchemaList({dir});
        T9_CHECK(ctx, !bad.parsed);
        T9_CHECK_CONTAINS(ctx, bad.error, QStringLiteral("无法解析共享 default.yaml"));

        // 只读性：分析前后共享文件内容一致，且无文件被创建。
        T9_CHECK(ctx, writeFile(dir + "/default.yaml",
                QByteArray("schema_list:\n  - schema: luna_pinyin\n")));
        const QByteArray before = readFile(dir + "/default.yaml");
        const RimeSchemaListAnalysis after = RimeCustomPatch::analyzeSharedSchemaList({dir});
        T9_CHECK(ctx, after.parsed);
        T9_CHECK_EQ(ctx, readFile(dir + "/default.yaml"), before);
        T9_CHECK(ctx, !QFile::exists(dir + "/xiaobai_simp.schema.yaml"));

        // schemaFileExists
        T9_CHECK(ctx, RimeCustomPatch::schemaFileExists({dir}, QStringLiteral("luna_pinyin")));
        T9_CHECK(ctx, !RimeCustomPatch::schemaFileExists({dir}, QStringLiteral("bopomofo")));
        T9_CHECK(ctx, !RimeCustomPatch::schemaFileExists({QString()}, QStringLiteral("luna_pinyin")));
        T9_CHECK(ctx, !RimeCustomPatch::schemaFileExists({dir}, QStringLiteral("bad id")));

        // 多目录：default.yaml 只取第一个存在的目录（与 rime_deployer 一致），
        // 但方案文件可用性在全部目录中查找。
        const QString base = testRoot(QStringLiteral("tst_rime_patch_analyze"));
        const QString multiDir = base + "/rime-data";
        const QString extraDir = base + "/rime-data-2";
        T9_CHECK(ctx, QDir().mkpath(multiDir));
        T9_CHECK(ctx, QDir().mkpath(extraDir));
        // 注意：dir2 中的文件对"可用性"生效（schemaFileExists 多目录查找），
        // 但 default.yaml 仅取第一个存在的目录。
        T9_CHECK(ctx, writeFile(extraDir + "/bopomofo.schema.yaml", QByteArray("schema:\n")));
        T9_CHECK(ctx, RimeCustomPatch::schemaFileExists({multiDir, extraDir}, QStringLiteral("bopomofo")));
        T9_CHECK(ctx, writeFile(multiDir + "/default.yaml",
                QByteArray("schema_list:\n  - schema: bopomofo\n  - schema: luna_pinyin\n")));
        T9_CHECK(ctx, writeFile(multiDir + "/luna_pinyin.schema.yaml", QByteArray("schema:\n")));
        const RimeSchemaListAnalysis multi = RimeCustomPatch::analyzeSharedSchemaList({multiDir, extraDir});
        // bopomofo 文件位于第二个目录：仍视为可用。
        T9_CHECK(ctx, multi.parsed);
        T9_CHECK_EQ(ctx, multi.listedSchemas.join(QLatin1Char(',')), QStringLiteral("bopomofo,luna_pinyin"));
        T9_CHECK_EQ(ctx, multi.availableSchemas.join(QLatin1Char(',')), QStringLiteral("bopomofo,luna_pinyin"));
    }

    // ---------- listedSchemaIds：用户补丁 schema_list/schema_list/+ 提取 ----------
    {
        // 块列表 + schema_list/+ 混合，按出现顺序去重。
        const QByteArray mixed("patch:\n"
                               "  schema_list:\n"
                               "    - schema: pinyin\n"
                               "    - schema: stroke\n"
                               "  schema_list/+: \n"
                               "    - schema: xiaobai_simp\n"
                               "    - schema: pinyin\n");
        const QStringList ids = RimeCustomPatch::listedSchemaIds(mixed);
        T9_CHECK_EQ(ctx, ids.join(QLatin1Char(',')), QStringLiteral("pinyin,stroke,xiaobai_simp"));

        // 内联写法。
        T9_CHECK_EQ(ctx, RimeCustomPatch::listedSchemaIds(
                QByteArray("patch:\n  schema_list: [a, b]\n  schema_list/+: [c]\n")).join(QLatin1Char(',')),
                QStringLiteral("a,b,c"));

        // 无 schema_list 或不可解析：空列表，不报错。
        T9_CHECK(ctx, RimeCustomPatch::listedSchemaIds(QByteArray("patch:\n  menu/page_size: 9\n")).isEmpty());
        T9_CHECK(ctx, RimeCustomPatch::listedSchemaIds(QByteArray("not yaml at all\n")).isEmpty());
        T9_CHECK(ctx, RimeCustomPatch::listedSchemaIds(QByteArray()).isEmpty());
    }

    // ---------- effectiveSchemaList：共享可用 + 用户保留 + 确保启用方案 ----------
    {
        const QStringList shared{"luna_pinyin", "stroke"};
        const QStringList dirs{testRoot(QStringLiteral("tst_rime_patch_effective")) + "/rime-data"};
        T9_CHECK(ctx, QDir().mkpath(dirs.at(0)));
        T9_CHECK(ctx, writeFile(dirs.at(0) + "/luna_pinyin.schema.yaml", QByteArray("schema:\n")));
        T9_CHECK(ctx, writeFile(dirs.at(0) + "/stroke.schema.yaml", QByteArray("schema:\n")));
        T9_CHECK(ctx, writeFile(dirs.at(0) + "/xiaobai_simp.schema.yaml", QByteArray("schema:\n")));

        // 用户项过滤：存在文件的保留，缺失文件的丢弃；末尾确保启用方案。
        const QStringList effective = RimeCustomPatch::effectiveSchemaList(
                shared, {"pinyin", "stroke", "luna_pinyin"}, dirs, QStringLiteral("xiaobai_simp"));
        T9_CHECK_EQ(ctx, effective.join(QLatin1Char(',')),
                    QStringLiteral("luna_pinyin,stroke,xiaobai_simp"));

        // 空用户列表：共享可用 + 启用方案。
        T9_CHECK_EQ(ctx, RimeCustomPatch::effectiveSchemaList(shared, QStringList(), dirs,
                                                               QStringLiteral("xiaobai_simp")).join(QLatin1Char(',')),
                    QStringLiteral("luna_pinyin,stroke,xiaobai_simp"));

        // 非法 id 被忽略。
        T9_CHECK_EQ(ctx, RimeCustomPatch::effectiveSchemaList(shared, {QStringLiteral("bad id")}, dirs,
                                                               QString()).join(QLatin1Char(',')),
                    QStringLiteral("luna_pinyin,stroke"));

        // enableSchemaId 为空：仅共享可用项。
        T9_CHECK_EQ(ctx, RimeCustomPatch::effectiveSchemaList(shared, QStringList(), dirs,
                                                               QString()).join(QLatin1Char(',')),
                    QStringLiteral("luna_pinyin,stroke"));
    }

    // ---------- mergeEffectiveSchemaList：显式 schema_list 覆盖与幂等 ----------
    {
        // 旧 schema_list/+ 语义迁移：移除 + 并写入显式 schema_list，其它键/注释保留。
        const QByteArray legacy("# user settings\n"
                                "patch:\n"
                                "  \"menu/page_size\": 7\n"
                                "  schema_list/+: \n"
                                "    - schema: pinyin\n");
        QByteArray merged;
        QString error;
        T9_CHECK(ctx, RimeCustomPatch::mergeEffectiveSchemaList(
                legacy, {QStringLiteral("luna_pinyin"), QStringLiteral("stroke"),
                         QStringLiteral("xiaobai_simp")},
                &merged, nullptr, &error));
        T9_CHECK(ctx, merged.contains("schema_list:"));
        T9_CHECK(ctx, merged.contains("- schema: xiaobai_simp"));
        T9_CHECK_NOT_CONTAINS(ctx, merged, QByteArray("schema_list/+"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("\"menu/page_size\": 7"));
        T9_CHECK_CONTAINS(ctx, merged, QByteArray("# user settings"));

        // 幂等：相同清单重复合并无变化。
        QByteArray again;
        bool changed = true;
        T9_CHECK(ctx, RimeCustomPatch::mergeEffectiveSchemaList(
                merged, {QStringLiteral("luna_pinyin"), QStringLiteral("stroke"),
                         QStringLiteral("xiaobai_simp")},
                &again, &changed, &error));
        T9_CHECK_EQ(ctx, again, merged);
        T9_CHECK_EQ(ctx, changed, false);

        // 已存在显式 schema_list：替换为有效清单。
        QByteArray replaced;
        bool changed2 = true;
        T9_CHECK(ctx, RimeCustomPatch::mergeEffectiveSchemaList(
                QByteArray("patch:\n  schema_list:\n    - schema: pinyin\n"),
                {QStringLiteral("stroke")}, &replaced, &changed2, &error));
        T9_CHECK_EQ(ctx, replaced, QByteArray("patch:\n  schema_list:\n    - schema: stroke\n"));
        T9_CHECK_EQ(ctx, changed2, true);

        // 错误路径：空清单、非法 id、输出参数为空。
        QByteArray out;
        T9_CHECK(ctx, !RimeCustomPatch::mergeEffectiveSchemaList(QByteArray(), QStringList(), &out, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("有效方案清单为空"));
        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::mergeEffectiveSchemaList(QByteArray(),
                                                                 {QStringLiteral("bad id")}, &out, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("方案标识不合法"));
        error.clear();
        T9_CHECK(ctx, !RimeCustomPatch::mergeEffectiveSchemaList(QByteArray(),
                                                                  {QStringLiteral("a")}, nullptr, nullptr, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("输出参数为空"));
    }

    // ---------- F-C03 残余：共享 librime 版本判据 ----------
    {
        T9_CHECK_EQ(ctx, rimeSupportsSendSequence(QStringLiteral("1.4.0")), false);
        T9_CHECK_EQ(ctx, rimeSupportsSendSequence(QStringLiteral("1.5.0")), true);
        T9_CHECK_EQ(ctx, rimeSupportsSendSequence(QStringLiteral("1.17.0")), true);
        T9_CHECK_EQ(ctx, rimeSupportsSendSequence(QStringLiteral("2.0.0")), true);
        T9_CHECK_EQ(ctx, rimeSupportsSendSequence(QString()), false);
        T9_CHECK_EQ(ctx, rimeSupportsSendSequence(QStringLiteral("unknown")), false);
        T9_CHECK_EQ(ctx, rimeSupportsSendSequence(QStringLiteral(" 1.4.0+dfsg1-2+lua ")), false);
        T9_CHECK_EQ(ctx, rimeSupportsSendSequence(QStringLiteral("1.5.0~rc1")), true);
    }

    // ---------- F-C03 残余：schema key_binder/bindings 版本适配 ----------
    {
        const QByteArray ten =
                "key_binder:\n"
                "  import_preset: default\n"
                "  bindings:\n"
                "    # 把大键盘数字映射成小键盘数字\n"
                "    - {accept: 1, send: KP_1, when: has_menu}\n"
                "    - {accept: 1, send_sequence: \"{1}{Return}\", when: always}\n"
                "    - {accept: 2, send_sequence: \"{2}{Return}\", when: always}\n"
                "    - {accept: 3, send_sequence: \"{3}{Return}\", when: always}\n"
                "    - {accept: 4, send_sequence: \"{4}{Return}\", when: always}\n"
                "    - {accept: 5, send_sequence: \"{5}{Return}\", when: always}\n"
                "    - {accept: 6, send_sequence: \"{6}{Return}\", when: always}\n"
                "    - {accept: 7, send_sequence: \"{7}{Return}\", when: always}\n"
                "    - {accept: 8, send_sequence: \"{8}{Return}\", when: always}\n"
                "    - {accept: 9, send_sequence: \"{9}{Return}\", when: always}\n"
                "    - {accept: 0, send_sequence: \"{0}{Return}\", when: always}\n"
                "    - {accept: KP_Divide, send: Page_Up, when: has_menu}\n"
                "other_section:\n"
                "  note: '- {accept: 1, send_sequence: \"{1}{Return}\", when: always}'\n";
        QByteArray expected = ten;
        for (int n = 1; n <= 9; ++n) {
            const QByteArray from = QStringLiteral("- {accept: %1, send_sequence: \"{%1}{Return}\", when: always}").arg(n).toUtf8();
            const QByteArray to = QStringLiteral("- {accept: %1, send: KP_%1, when: always}").arg(n).toUtf8();
            expected.replace(from, to);
        }
        expected.replace("- {accept: 0, send_sequence: \"{0}{Return}\", when: always}",
                         "- {accept: 0, send: 0, when: always}");
        // 仅 key_binder/bindings 区块被适配；其它区块中的说明文本保持原样。
        const QByteArray preservedNote = "  note: '- {accept: 1, send_sequence: \"{1}{Return}\", when: always}'\n";
        expected.replace("  note: '- {accept: 1, send: KP_1, when: always}'\n", preservedNote);
        T9_CHECK_CONTAINS(ctx, expected, preservedNote);

        QByteArray adapted;
        QString error;
        T9_CHECK(ctx, adaptSchemaBindingsForLibrime(ten, QStringLiteral("1.4.0"), &adapted, &error));
        T9_CHECK(ctx, error.isEmpty());
        T9_CHECK_EQ(ctx, adapted, expected);
        T9_CHECK_EQ(ctx, adapted.count("send_sequence"), 1); // 仅 other_section 注释/说明段保留
        for (int n = 1; n <= 9; ++n) {
            T9_CHECK_CONTAINS(ctx, adapted,
                              QStringLiteral("- {accept: %1, send: KP_%1, when: always}").arg(n).toUtf8());
        }
        T9_CHECK_CONTAINS(ctx, adapted, QByteArray("- {accept: 0, send: 0, when: always}"));

        // 幂等：已适配内容再次适配保持完全一致。
        QByteArray again;
        T9_CHECK(ctx, adaptSchemaBindingsForLibrime(adapted, QStringLiteral("1.4.0"), &again, &error));
        T9_CHECK_EQ(ctx, again, adapted);

        // >=1.5 原样返回。
        QByteArray unchanged;
        T9_CHECK(ctx, adaptSchemaBindingsForLibrime(ten, QStringLiteral("1.17.0"), &unchanged, &error));
        T9_CHECK_EQ(ctx, unchanged, ten);

        // 空版本按 1.4.0 降级。
        QByteArray emptyVersion;
        T9_CHECK(ctx, adaptSchemaBindingsForLibrime(ten, QString(), &emptyVersion, &error));
        T9_CHECK_EQ(ctx, emptyVersion, expected);
    }

    // ---------- CRLF、行内注释、缩进与非 key_binder 区块保护 ----------
    {
        QByteArray crlf =
                "key_binder:\r\n"
                "  bindings:\r\n"
                "    - {accept: 1, send_sequence: \"{1}{Return}\", when: always}  # inline\r\n"
                "    - {accept: 2, send_sequence: \"{2}{Return}\", when: always}\r\n"
                "    - {accept: 3, send_sequence: \"{3}{Return}\", when: always}\r\n"
                "    - {accept: 4, send_sequence: \"{4}{Return}\", when: always}\r\n"
                "    - {accept: 5, send_sequence: \"{5}{Return}\", when: always}\r\n"
                "    - {accept: 6, send_sequence: \"{6}{Return}\", when: always}\r\n"
                "    - {accept: 7, send_sequence: \"{7}{Return}\", when: always}\r\n"
                "    - {accept: 8, send_sequence: \"{8}{Return}\", when: always}\r\n"
                "    - {accept: 9, send_sequence: \"{9}{Return}\", when: always}\r\n"
                "    - {accept: 0, send_sequence: \"{0}{Return}\", when: always}\r\n"
                "other:\r\n"
                "  - {accept: 1, send_sequence: \"{1}{Return}\", when: always}\r\n";
        QByteArray out;
        QString error;
        T9_CHECK(ctx, adaptSchemaBindingsForLibrime(crlf, QStringLiteral("1.4.0"), &out, &error));
        T9_CHECK_EQ(ctx, out.count("\r\n"), crlf.count("\r\n"));
        T9_CHECK_CONTAINS(ctx, out, QByteArray("- {accept: 1, send: KP_1, when: always}\r\n"));
        T9_CHECK_EQ(ctx, out.count("send_sequence"), 1);
    }

    // ---------- 部分缺失/畸形报错且不输出半成品；0 条通过；输出为空报错 ----------
    {
        const QByteArray partial =
                "key_binder:\n"
                "  bindings:\n"
                "    - {accept: 1, send_sequence: \"{1}{Return}\", when: always}\n"
                "    - {accept: 2, send_sequence: \"{2}{Return}\", when: always}\n";
        QByteArray out = QByteArray("SENTINEL");
        QString error;
        T9_CHECK(ctx, !adaptSchemaBindingsForLibrime(partial, QStringLiteral("1.4.0"), &out, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("不完整"));
        T9_CHECK_EQ(ctx, out, QByteArray("SENTINEL"));

        const QByteArray malformed =
                "key_binder:\n"
                "  bindings:\n"
                "    - {accept: 7, send_sequence: \"{7}{Return}\", when: has_menu}\n";
        error.clear();
        T9_CHECK(ctx, !adaptSchemaBindingsForLibrime(malformed, QStringLiteral("1.4.0"), &out, &error));
        T9_CHECK_CONTAINS(ctx, error, QStringLiteral("未预期"));
        T9_CHECK_EQ(ctx, out, QByteArray("SENTINEL"));

        const QByteArray noMatch = "key_binder:\n  bindings:\n    - {accept: 1, send: 1, when: always}\n";
        error.clear();
        T9_CHECK(ctx, adaptSchemaBindingsForLibrime(noMatch, QStringLiteral("1.4.0"), &out, &error));
        T9_CHECK_EQ(ctx, out, noMatch);

        error.clear();
        T9_CHECK(ctx, !adaptSchemaBindingsForLibrime(QByteArray(), QStringLiteral("1.4.0"), nullptr, &error));
    }

    return finish(ctx, "tst_rime_patch");
}
