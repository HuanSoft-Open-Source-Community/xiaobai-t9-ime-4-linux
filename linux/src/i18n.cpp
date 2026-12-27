// SPDX-License-Identifier: GPL-3.0-or-later
#include "t9linux/i18n.h"

#include "t9linux/xdg_paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QTranslator>

namespace t9 {
namespace i18n {

namespace {

const char *const kChinese = "zh_CN";
const char *const kEnglish = "en_US";
const char *const kTranslatorObjectName = "t9I18nTranslator";

QString stripLocaleSuffix(const QString &value)
{
    QString text = value.trimmed();
    const int encoding = text.indexOf(QLatin1Char('.'));
    if (encoding >= 0) {
        text.truncate(encoding);
    }
    const int modifier = text.indexOf(QLatin1Char('@'));
    if (modifier >= 0) {
        text.truncate(modifier);
    }
    return text.trimmed();
}

QString localeToLanguageTag(const QString &localeValue)
{
    QString text = stripLocaleSuffix(localeValue).toLower();
    if (text.isEmpty()) {
        return QString();
    }
    text.replace(QLatin1Char('-'), QLatin1Char('_'));
    if (text == QLatin1String("zh") || text.startsWith(QLatin1String("zh_"))) {
        return QString::fromLatin1(kChinese);
    }
    if (text == QLatin1String("en") || text.startsWith(QLatin1String("en_"))) {
        return QString::fromLatin1(kEnglish);
    }
    return QString();
}

void removeInstalledTranslator(QCoreApplication *application)
{
    const QList<QTranslator *> existing =
        application->findChildren<QTranslator *>(QString::fromLatin1(kTranslatorObjectName));
    for (QTranslator *translator : existing) {
        application->removeTranslator(translator);
        delete translator;
    }
}

} // namespace

QString canonicalLanguageTag(const QString &value, bool *ok)
{
    if (ok) {
        *ok = false;
    }
    const QString raw = stripLocaleSuffix(value);
    if (raw.isEmpty()) {
        return QString();
    }
    const QString lowered = raw.toLower();
    if (lowered == QLatin1String("auto")) {
        if (ok) {
            *ok = true;
        }
        return QStringLiteral("auto");
    }
    QString normalized = lowered;
    normalized.replace(QLatin1Char('-'), QLatin1Char('_'));
    if (normalized == QLatin1String("zh") || normalized == QLatin1String("zh_cn")
        || normalized == QLatin1String("zh_hans") || normalized == QLatin1String("zh_hans_cn")) {
        if (ok) {
            *ok = true;
        }
        return QString::fromLatin1(kChinese);
    }
    if (normalized == QLatin1String("en") || normalized == QLatin1String("en_us")) {
        if (ok) {
            *ok = true;
        }
        return QString::fromLatin1(kEnglish);
    }
    return QString();
}

QString selectLanguageTag(const QString &requestedTag, const QProcessEnvironment &environment)
{
    bool requestedOk = false;
    const QString requested = canonicalLanguageTag(requestedTag, &requestedOk);
    if (requestedOk && requested != QLatin1String("auto")) {
        return requested;
    }

    const QString envValue = environment.value(QStringLiteral("T9_LANG")).trimmed();
    if (!envValue.isEmpty()) {
        bool envOk = false;
        const QString envTag = canonicalLanguageTag(envValue, &envOk);
        if (envOk && envTag != QLatin1String("auto")) {
            return envTag;
        }
    }

    const char *const localeKeys[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    for (const char *rawKey : localeKeys) {
        const QString localeValue = environment.value(QString::fromLatin1(rawKey)).trimmed();
        if (localeValue.isEmpty()) {
            continue;
        }
        const QString tag = localeToLanguageTag(localeValue);
        // 首个已设置的 locale 决定语言；C/POSIX 或未支持语言回退到源语言中文。
        return tag.isEmpty() ? QString::fromLatin1(kChinese) : tag;
    }
    return QString::fromLatin1(kChinese);
}

QStringList translationDirectories(const QString &applicationDir, const QProcessEnvironment &environment)
{
    const XdgPaths paths(environment);
    QStringList result;
    const QString envDir = environment.value(QStringLiteral("T9_I18N_DIR")).trimmed();
    if (!envDir.isEmpty()) {
        // 显式环境变量优先；相对路径不按当前工作目录解析，直接忽略并回退应用相对路径。
        if (QDir::isAbsolutePath(envDir)) {
            const QString resolved = paths.resolveSystemPath(QDir::cleanPath(envDir));
            if (!resolved.isEmpty() && !result.contains(resolved)) {
                result.append(resolved);
            }
        }
    }

    const QString appDir = applicationDir.trimmed();
    QString effectiveAppDir;
    if (appDir.isEmpty()) {
        effectiveAppDir = runtimeApplicationDirectory();
    } else if (QDir::isAbsolutePath(appDir)) {
        effectiveAppDir = QDir::cleanPath(appDir);
    } else {
        // 应用目录必须是绝对路径：拒绝相对路径以免隐式回落到当前工作目录。
        effectiveAppDir.clear();
    }
    if (!effectiveAppDir.isEmpty()) {
        const QString candidate = QDir::cleanPath(effectiveAppDir + QStringLiteral("/../share/t9linux/i18n"));
        const QString resolved = paths.resolveSystemPath(candidate);
        if (!resolved.isEmpty() && !result.contains(resolved)) {
            result.append(resolved);
        }
    }
    return result;
}

QString runtimeApplicationDirectory()
{
    if (!QCoreApplication::instance()) {
        return QString();
    }
    // 通过动态加载器显式启动时（ld-linux --library-path ... <程序>），/proc/self/exe
    // 指向加载器本身；此时以 argv[0] 给出的程序路径为准（加载器会还原 argv[0]）。
    const QString selfName = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
    const bool viaLoader = selfName.startsWith(QStringLiteral("ld-"))
        || selfName == QLatin1String("ld.so");
    if (viaLoader) {
        const QStringList args = QCoreApplication::arguments();
        if (!args.isEmpty()) {
            const QFileInfo program(args.first());
            // argv[0] 可能由调用者以相对路径给出；这里只解析程序自身位置，不搜索资源目录。
            if (program.isFile() && program.isExecutable()) {
                return QDir::cleanPath(program.absolutePath());
            }
        }
    }
    return QDir::cleanPath(QCoreApplication::applicationDirPath());
}

TranslationResult installTranslator(QCoreApplication *application, const QString &catalogName,
                                    const QString &requestedTag, const QProcessEnvironment &environment,
                                    const QString &applicationDir)
{
    TranslationResult result;
    result.languageTag = selectLanguageTag(requestedTag, environment);

    if (!application) {
        result.error = QStringLiteral("内部错误：QCoreApplication 为空");
        return result;
    }
    const QString catalog = catalogName.trimmed();
    if (catalog.isEmpty() || catalog.contains(QLatin1Char('/')) || catalog.contains(QLatin1Char('\\'))
        || catalog.contains(QStringLiteral(".."))) {
        result.error = QStringLiteral("内部错误：翻译域名为空或不合法");
        return result;
    }

    // 先移除旧翻译器：切换语言或加载失败都回退到源语言，不保留错误语言的译文。
    removeInstalledTranslator(application);

    const QStringList directories = translationDirectories(applicationDir, environment);
    if (directories.isEmpty()) {
        result.error = QStringLiteral("未找到可用的翻译目录（需 T9_I18N_DIR 绝对路径或安装后的 share/t9linux/i18n）");
        return result;
    }

    const QString fileName = QStringLiteral("%1_%2.qm").arg(catalog, result.languageTag);
    QStringList attempted;
    for (const QString &directory : directories) {
        const QString filePath = QDir(directory).filePath(fileName);
        attempted.append(filePath);
        if (!QFileInfo(filePath).isFile()) {
            continue;
        }
        auto *translator = new QTranslator(application);
        translator->setObjectName(QString::fromLatin1(kTranslatorObjectName));
        if (translator->load(filePath)) {
            application->installTranslator(translator);
            result.loaded = true;
            result.filePath = filePath;
            result.error.clear();
            return result;
        }
        delete translator;
        result.filePath = filePath;
        result.error = QStringLiteral("无法加载翻译文件：%1").arg(filePath);
        return result;
    }

    result.filePath = attempted.value(0);
    result.error = QStringLiteral("未找到翻译文件：%1").arg(attempted.join(QStringLiteral("、")));
    return result;
}

} // namespace i18n
} // namespace t9
