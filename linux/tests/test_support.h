// SPDX-License-Identifier: GPL-3.0-or-later
// 测试基础设施：不依赖外部测试框架；所有临时文件仅写入 T9_TEST_TMP 指定目录。
#pragma once

#include <QByteArray>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <cstdio>
#include <cstdlib>

namespace t9test {

struct Context {
    int checks = 0;
    int failures = 0;
};

/// 在 T9_TEST_TMP 下创建并清空 <name> 子目录；未配置 T9_TEST_TMP 时直接终止测试进程。
QString testRoot(const QString &name);

/// 写入文件（自动创建父目录并按 mode 设置权限，默认 0644）。
bool writeFile(const QString &path, const QByteArray &content, int mode = 0644);

/// 写入 #!/bin/sh 脚本并设为可执行（0755）。
bool writeScript(const QString &path, const QByteArray &body);

/// 读取整个文件；失败返回空 QByteArray。
QByteArray readFile(const QString &path);

/// 单引号 shell 引用，用于在生成的假命令脚本中安全嵌入路径。
QString shellQuote(const QString &value);

/// 构造隔离环境：HOME/XDG_* 全部指向 root 下独立目录，PATH 仅含 /usr/bin:/bin，
/// 不继承外部 T9_SYSROOT/DBUS_SESSION_BUS_ADDRESS 等变量；sysroot 非空时写入 T9_SYSROOT。
/// XDG_RUNTIME_DIR 指向 root/xdg-runtime；DBUS_SESSION_BUS_ADDRESS 指向本测试进程内的
/// 假 AF_UNIX 抽象总线（仅可连接，不通信），不触碰宿主真实会话总线。
QProcessEnvironment baseEnv(const QString &root, const QString &sysroot = QString());

/// 设置可执行位。
bool setExecutable(const QString &path);

template <typename T>
QString describe(const T &value)
{
    QString text;
    QDebug debug(&text);
    debug << value;
    return text.trimmed();
}

int finish(const Context &ctx, const char *name);

} // namespace t9test

#define T9_CHECK(ctx, condition)                                                                  \
    do {                                                                                          \
        ++(ctx).checks;                                                                           \
        if (!(condition)) {                                                                       \
            ++(ctx).failures;                                                                     \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);            \
        }                                                                                         \
    } while (false)

#define T9_CHECK_EQ(ctx, actual, expected)                                                        \
    do {                                                                                          \
        ++(ctx).checks;                                                                           \
        const auto t9_actual = (actual);                                                          \
        const auto t9_expected = (expected);                                                      \
        if (!(t9_actual == t9_expected)) {                                                        \
            ++(ctx).failures;                                                                     \
            std::fprintf(stderr, "FAIL %s:%d: %s == %s\n  actual:   %s\n  expected: %s\n",        \
                         __FILE__, __LINE__, #actual, #expected,                                  \
                         qPrintable(t9test::describe(t9_actual)),                                 \
                         qPrintable(t9test::describe(t9_expected)));                              \
        }                                                                                         \
    } while (false)

#define T9_CHECK_CONTAINS(ctx, haystack, needle)                                                  \
    do {                                                                                          \
        ++(ctx).checks;                                                                           \
        const auto &t9_haystack = (haystack);                                                     \
        const auto &t9_needle = (needle);                                                         \
        if (!t9_haystack.contains(t9_needle)) {                                                   \
            ++(ctx).failures;                                                                     \
            std::fprintf(stderr, "FAIL %s:%d: %s contains %s\n  haystack: %s\n  needle:   %s\n",  \
                         __FILE__, __LINE__, #haystack, #needle,                                  \
                         qPrintable(t9test::describe(t9_haystack)),                               \
                         qPrintable(t9test::describe(t9_needle)));                                \
        }                                                                                         \
    } while (false)

#define T9_CHECK_NOT_CONTAINS(ctx, haystack, needle)                                              \
    do {                                                                                          \
        ++(ctx).checks;                                                                           \
        const auto &t9_haystack = (haystack);                                                     \
        const auto &t9_needle = (needle);                                                         \
        if (t9_haystack.contains(t9_needle)) {                                                    \
            ++(ctx).failures;                                                                     \
            std::fprintf(stderr, "FAIL %s:%d: %s must not contain %s\n  haystack: %s\n",          \
                         __FILE__, __LINE__, #haystack, #needle,                                  \
                         qPrintable(t9test::describe(t9_haystack)));                              \
        }                                                                                         \
    } while (false)
