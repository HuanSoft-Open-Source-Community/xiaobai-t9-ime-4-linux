// SPDX-License-Identifier: GPL-3.0-or-later
// Qt i18n 基础设施：语言标签解析、翻译目录解析与运行时 QTranslator 加载。
//
// 约定：
//   - 源语言为中文（zh_CN），支持 zh_CN / en_US 两套翻译；
//   - 翻译文件命名：<catalog>_<languageTag>.qm，例如 t9-installer_en_US.qm；
//   - 目录候选仅来自显式参数、环境变量 T9_I18N_DIR 或安装后应用相对路径
//     <appDir>/../share/t9linux/i18n；不搜索当前工作目录或源码树；
//   - 所有路径经 XdgPaths::resolveSystemPath（T9_SYSROOT）解析；
//   - 语言优先级：显式 --lang（非 auto）> 环境变量 T9_LANG > LC_ALL / LC_MESSAGES / LANG > zh_CN。
#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

class QCoreApplication;

namespace t9 {
namespace i18n {

/// 翻译加载结果：loaded 为 true 时已安装 QTranslator；失败时 error 说明原因，界面回退源语言。
struct TranslationResult {
    bool loaded = false;
    QString languageTag;
    QString filePath;
    QString error;
};

/// 规范化语言标签：auto、zh_CN（接受 zh、zh-CN、zh_Hans、带编码/修饰后缀）或
/// en_US（接受 en、en-US、带编码/修饰后缀）。无法识别时返回空字符串并令 *ok=false。
QString canonicalLanguageTag(const QString &value, bool *ok = nullptr);

/// 解析实际使用的语言标签（总是返回 zh_CN 或 en_US）。优先级：
///   requestedTag（非 auto）> 环境变量 T9_LANG（有效值）> LC_ALL/LC_MESSAGES/LANG > zh_CN。
QString selectLanguageTag(const QString &requestedTag = QStringLiteral("auto"),
                          const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment());

/// 有序翻译目录候选（最多两项，实际按优先级择优）：
///   1. T9_I18N_DIR（非空时必须为绝对路径，经 XdgPaths::resolveSystemPath 映射）；
///   2. 应用相对路径 <applicationDir>/../share/t9linux/i18n（经映射）。
/// 不返回当前工作目录或源码树路径。applicationDir 为空时使用 runtimeApplicationDirectory()；
/// 显式传入相对 applicationDir 时忽略该项（非空 T9_I18N_DIR 相对路径同样忽略）。
QStringList translationDirectories(const QString &applicationDir = QString(),
                                   const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment());

/// 加载 <catalogName>_<languageTag>.qm 并安装到 application。加载新翻译前会移除之前由本函数
/// 安装的翻译器；目录/文件缺失或加载失败时返回 loaded=false，error 为可读原因。
TranslationResult installTranslator(QCoreApplication *application,
                                    const QString &catalogName,
                                    const QString &requestedTag = QStringLiteral("auto"),
                                    const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment(),
                                    const QString &applicationDir = QString());

/// 当前可执行文件所在目录（只读；loader-aware）：常规启动为 applicationDirPath()；
/// 若通过 ELF 动态加载器显式启动（沙箱 t9-run 等），/proc/self/exe 指向加载器时回退
/// 解析命令行参数中的程序绝对路径。无 QCoreApplication 时返回空字符串。
QString runtimeApplicationDirectory();

} // namespace i18n
} // namespace t9
