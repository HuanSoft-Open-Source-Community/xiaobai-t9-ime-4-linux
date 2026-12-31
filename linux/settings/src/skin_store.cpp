// SPDX-License-Identifier: GPL-3.0-or-later
// 皮肤核心库实现。详见 skin_store.h 与 docs/control-center.md。
#include "skin_store.h"

#include "skin_image.h"
#include "skin_ini.h"
#include "skin_fcitx4.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMap>
#include <QProcessEnvironment>
#include <QThread>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QVector>

#include <QtDBus/QDBusConnection>
#include <QtDBus/QDBusMessage>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <functional>

#include <unistd.h>

namespace t9 {

namespace {

constexpr qint64 kMaxThemeConfBytes = 1024 * 1024;
constexpr qint64 kMaxSkinJsonBytes = 1024 * 1024;
constexpr qint64 kMaxPackageTotalBytes = 5 * 1024 * 1024;
constexpr int kMaxPackagePngCount = 64;
constexpr int kMaxKeptTransactions = 20;
constexpr qint64 kMaxBackupBytes = 20 * 1024 * 1024;

QFileDevice::Permissions perms0644()
{
    return QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther;
}

QFileDevice::Permissions perms0600()
{
    return QFileDevice::ReadOwner | QFileDevice::WriteOwner;
}

QString nowIsoUtc()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

QString sha256Hex(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

QString sha256Prefixed(const QByteArray &bytes)
{
    return QStringLiteral("sha256:") + sha256Hex(bytes);
}

bool pathExists(const QString &path)
{
    const QFileInfo fi(path);
    return fi.exists() || fi.isSymLink();
}

bool pathHasSymlinkUnder(const QString &base, const QString &relative)
{
    if (base.isEmpty()) {
        return false;
    }
    QString current = base;
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    const QStringList parts = relative.split(QLatin1Char('/'), Qt::SkipEmptyParts);
#else
    const QStringList parts = relative.split(QLatin1Char('/'), QString::SkipEmptyParts);
#endif
    for (const QString &part : parts) {
        current += QLatin1Char('/') + part;
        const QFileInfo fi(current);
        if (fi.isSymLink()) {
            return true;
        }
        if (!fi.exists()) {
            return false;
        }
    }
    return false;
}

bool readFileLimited(const QString &path, qint64 maxBytes, QByteArray *out, QString *error)
{
    const QFileInfo fi(path);
    if (fi.isSymLink()) {
        if (error) {
            *error = QStringLiteral("拒绝符号链接路径：%1").arg(path);
        }
        return false;
    }
    if (!fi.exists()) {
        if (error) {
            *error = QStringLiteral("文件不存在：%1").arg(path);
        }
        return false;
    }
    if (!fi.isFile()) {
        if (error) {
            *error = QStringLiteral("不是常规文件：%1").arg(path);
        }
        return false;
    }
    if (maxBytes > 0 && fi.size() > maxBytes) {
        if (error) {
            *error = QStringLiteral("文件超过 2 MiB 上限（%1 字节）：%2").arg(maxBytes).arg(path);
        }
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("无法读取文件：%1（%2）").arg(path, file.errorString());
        }
        return false;
    }
    const QByteArray data = file.readAll();
    file.close();
    if (maxBytes > 0 && data.size() > maxBytes) {
        if (error) {
            *error = QStringLiteral("文件超过 2 MiB 上限（%1 字节）：%2").arg(maxBytes).arg(path);
        }
        return false;
    }
    *out = data;
    return true;
}

bool writeFileAtomic(const QString &path, const QByteArray &data, QFileDevice::Permissions perms, QString *error)
{
    const QFileInfo fi(path);
    if (fi.isSymLink()) {
        if (error) {
            *error = QStringLiteral("拒绝覆盖符号链接：%1").arg(path);
        }
        return false;
    }
    if (fi.exists() && !fi.isFile()) {
        if (error) {
            *error = QStringLiteral("目标不是常规文件：%1").arg(path);
        }
        return false;
    }
    const QString dir = fi.absolutePath();
    if (!QDir().mkpath(dir)) {
        if (error) {
            *error = QStringLiteral("无法创建目录：%1").arg(dir);
        }
        return false;
    }
    static std::atomic<quint64> counter{0};
    const QString tmp = path + QStringLiteral(".tmp-%1-%2")
                                  .arg(QCoreApplication::applicationPid())
                                  .arg(counter.fetch_add(1));
    QFile file(tmp);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) {
            *error = QStringLiteral("无法创建临时文件：%1（%2）").arg(tmp, file.errorString());
        }
        return false;
    }
    const qint64 written = file.write(data);
    if (written != data.size()) {
        if (error) {
            *error = QStringLiteral("写入临时文件失败：%1").arg(tmp);
        }
        file.close();
        QFile::remove(tmp);
        return false;
    }
    file.flush();
    if (file.handle() >= 0) {
        ::fsync(file.handle());
    }
    file.setPermissions(perms);
    file.close();
    const QByteArray tmpName = QFile::encodeName(tmp);
    const QByteArray pathName = QFile::encodeName(path);
    if (::rename(tmpName.constData(), pathName.constData()) != 0) {
        if (error) {
            *error = QStringLiteral("原子替换失败：%1（%2）").arg(path, QString::fromLocal8Bit(std::strerror(errno)));
        }
        QFile::remove(tmp);
        return false;
    }
    return true;
}

bool mkdirp(const QString &dir)
{
    const QFileInfo fi(dir);
    if (fi.isSymLink()) {
        return false;
    }
    if (fi.exists()) {
        return fi.isDir();
    }
    return QDir().mkpath(dir);
}

bool renamePath(const QString &from, const QString &to, QString *error)
{
    if (!pathExists(from)) {
        if (error) {
            *error = QStringLiteral("源路径不存在：%1").arg(from);
        }
        return false;
    }
    if (pathExists(to)) {
        if (error) {
            *error = QStringLiteral("目标路径已存在：%1").arg(to);
        }
        return false;
    }
    if (!QDir().mkpath(QFileInfo(to).absolutePath())) {
        if (error) {
            *error = QStringLiteral("无法创建目标目录");
        }
        return false;
    }
    if (::rename(QFile::encodeName(from).constData(), QFile::encodeName(to).constData()) != 0) {
        if (error) {
            *error = QStringLiteral("移动失败：%1 → %2（%3）")
                         .arg(from, to, QString::fromLocal8Bit(std::strerror(errno)));
        }
        return false;
    }
    return true;
}

void removeTree(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.exists() && !fi.isSymLink()) {
        return;
    }
    if (fi.isSymLink() || !fi.isDir()) {
        QFile::remove(path);
        return;
    }
    QDir(path).removeRecursively();
}

bool copyFlatTree(const QString &sourceDir, const QString &targetDir, QString *error)
{
    const QFileInfo sourceInfo(sourceDir);
    if (sourceInfo.isSymLink() || !sourceInfo.isDir()) {
        if (error) {
            *error = QStringLiteral("暂存目录不可用：%1").arg(sourceDir);
        }
        return false;
    }
    if (pathExists(targetDir)) {
        if (error) {
            *error = QStringLiteral("目标已存在：%1").arg(targetDir);
        }
        return false;
    }
    if (!QDir().mkpath(targetDir)) {
        if (error) {
            *error = QStringLiteral("无法创建目录：%1").arg(targetDir);
        }
        return false;
    }
    const QFileInfoList entries =
        QDir(sourceDir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        if (entry.isSymLink() || entry.isDir() || !entry.isFile()) {
            if (error) {
                *error = QStringLiteral("主题目录包含非常规条目：%1").arg(entry.fileName());
            }
            return false;
        }
        const QString target = targetDir + QLatin1Char('/') + entry.fileName();
        if (!QFile::copy(entry.absoluteFilePath(), target)) {
            if (error) {
                *error = QStringLiteral("复制文件失败：%1").arg(entry.fileName());
            }
            return false;
        }
        QFile::setPermissions(target, perms0644());
    }
    return true;
}

qint64 dirSize(const QString &dirPath)
{
    qint64 total = 0;
    const QFileInfoList entries =
        QDir(dirPath).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        if (entry.isSymLink()) {
            continue;
        }
        if (entry.isDir()) {
            total += dirSize(entry.absoluteFilePath());
        } else if (entry.isFile()) {
            total += entry.size();
        }
    }
    return total;
}

/// 主题目录摘要：按文件名排序的 (name,size,sha256(内容)) 清单的 SHA-256。目录不存在时 digest 为空串。
bool computeDirDigest(const QString &dirPath, QString *digest, QString *error)
{
    digest->clear();
    const QFileInfo di(dirPath);
    if (di.isSymLink()) {
        if (error) {
            *error = QStringLiteral("主题目录是符号链接：%1").arg(dirPath);
        }
        return false;
    }
    if (!di.exists()) {
        return true;
    }
    if (!di.isDir()) {
        if (error) {
            *error = QStringLiteral("主题路径不是目录：%1").arg(dirPath);
        }
        return false;
    }
    const QFileInfoList entries =
        QDir(dirPath).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    QStringList names;
    for (const QFileInfo &entry : entries) {
        if (entry.isSymLink()) {
            if (error) {
                *error = QStringLiteral("主题目录包含符号链接：%1").arg(entry.fileName());
            }
            return false;
        }
        if (entry.isDir()) {
            if (error) {
                *error = QStringLiteral("主题目录包含子目录：%1").arg(entry.fileName());
            }
            return false;
        }
        if (!entry.isFile()) {
            if (error) {
                *error = QStringLiteral("主题目录包含非常规文件：%1").arg(entry.fileName());
            }
            return false;
        }
        names.append(entry.fileName());
    }
    names.sort();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArrayLiteral("t9-skin-dir-v1\n"));
    for (const QString &name : names) {
        QByteArray bytes;
        QString err;
        if (!readFileLimited(dirPath + QLatin1Char('/') + name, kSkinMaxPngBytes + kMaxThemeConfBytes, &bytes, &err)) {
            if (error) {
                *error = err;
            }
            return false;
        }
        hash.addData(name.toUtf8());
        hash.addData(QByteArray("\0", 1));
        hash.addData(QByteArray::number(bytes.size()));
        hash.addData(QByteArray("\0", 1));
        hash.addData(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        hash.addData(QByteArray("\n", 1));
    }
    *digest = QStringLiteral("sha256:") + QString::fromLatin1(hash.result().toHex());
    return true;
}

bool isSafePngFileName(const QString &name)
{
    if (name.isEmpty() || name.size() > 128 || !name.endsWith(QLatin1String(".png"))) {
        return false;
    }
    for (const QChar c : name) {
        const ushort u = c.unicode();
        const bool allowed = (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u == '.'
                             || u == '_' || u == '-';
        if (!allowed) {
            return false;
        }
    }
    if (name == QLatin1String(".png") || name.startsWith(QLatin1String(".."))) {
        return false;
    }
    return true;
}

bool readThemePng(const QString &dir, const QString &name, QByteArray *bytes, QString *error)
{
    if (!isSafePngFileName(name)) {
        if (error) {
            *error = QStringLiteral("图片文件名非法：\"%1\"").arg(name);
        }
        return false;
    }
    const QString path = dir + QLatin1Char('/') + name;
    QString err;
    if (!readFileLimited(path, kSkinMaxPngBytes, bytes, &err)) {
        if (error) {
            *error = QStringLiteral("读取图片 %1 失败：%2").arg(name, err);
        }
        return false;
    }
    QString perr;
    if (!skinValidatePngBytes(*bytes, nullptr, &perr)) {
        if (error) {
            *error = QStringLiteral("图片 %1 校验失败：%2").arg(name, perr);
        }
        return false;
    }
    return true;
}

QString sanitizeThemeIdBase(const QString &raw)
{
    QString s = raw.trimmed().toLower();
    if (s.endsWith(QLatin1String(".t9skin"))) {
        s.chop(7);
    }
    QString out;
    out.reserve(s.size());
    for (const QChar c : s) {
        const ushort u = c.unicode();
        if ((u >= 'a' && u <= 'z') || (u >= '0' && u <= '9') || u == '.' || u == '_' || u == '-') {
            out.append(c);
        } else {
            out.append(QLatin1Char('-'));
        }
    }
    while (!out.isEmpty()) {
        const QChar c = out.at(0);
        const bool alnum = (c >= QLatin1Char('a') && c <= QLatin1Char('z'))
                           || (c >= QLatin1Char('0') && c <= QLatin1Char('9'));
        if (alnum) {
            break;
        }
        out.remove(0, 1);
    }
    if (out.size() > 56) {
        out.truncate(56);
    }
    if (out.isEmpty()) {
        out = QStringLiteral("theme");
    }
    return out;
}

QStringList referencedImages(const SkinTheme &theme)
{
    QStringList result;
    for (const QString &key : SkinTheme::knownKeys()) {
        if (!(key.endsWith(QLatin1String("/Image")) || key.endsWith(QLatin1String("/Overlay"))
              || key == QLatin1String("InputPanel/BlurMask"))) {
            continue;
        }
        const QString name = theme.value(key).trimmed();
        if (!name.isEmpty() && !result.contains(name)) {
            result.append(name);
        }
    }
    return result;
}

bool validateRecipe(const SkinRoleRecipe &recipe, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (recipe.radius < 0 || recipe.radius > 32) {
        return fail(QStringLiteral("圆角半径超出 0–32"));
    }
    if (recipe.borderWidth < 0 || recipe.borderWidth > 8) {
        return fail(QStringLiteral("描边宽度超出 0–8"));
    }
    if (recipe.shadowBlur < 0 || recipe.shadowBlur > 16) {
        return fail(QStringLiteral("投影模糊超出 0–16"));
    }
    if (recipe.shadowDx < -16 || recipe.shadowDx > 16 || recipe.shadowDy < -16 || recipe.shadowDy > 16) {
        return fail(QStringLiteral("投影偏移超出 -16–16"));
    }
    bool ok = false;
    SkinTheme::normalizeColor(recipe.fill, &ok);
    if (!ok) {
        return fail(QStringLiteral("填充色非法：%1").arg(recipe.fill));
    }
    SkinTheme::normalizeColor(recipe.border, &ok);
    if (!ok) {
        return fail(QStringLiteral("描边色非法：%1").arg(recipe.border));
    }
    if (recipe.shadow) {
        SkinTheme::normalizeColor(recipe.shadowColor, &ok);
        if (!ok) {
            return fail(QStringLiteral("投影色非法：%1").arg(recipe.shadowColor));
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// 状态结构
// ---------------------------------------------------------------------------

struct IniSlot {
    bool present = false;
    QString value;
};

bool sameIniSlots(const QMap<QString, IniSlot> &a, const QMap<QString, IniSlot> &b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (auto it = a.constBegin(); it != a.constEnd(); ++it) {
        const auto jt = b.constFind(it.key());
        if (jt == b.constEnd() || jt->present != it->present || jt->value != it->value) {
            return false;
        }
    }
    return true;
}

struct StoredTheme {
    QString origin;
    QString presetId;
    QString family;
    bool dark = false;
    QString digest;
    QString updatedAt;
    std::array<SkinImageMode, kSkinImageRoleCount> modes{};
    SkinRecipeSet recipes{};
    QString baselineDigest;
    std::array<SkinImageMode, kSkinImageRoleCount> baselineModes{};
    SkinRecipeSet baselineRecipes{};
};

struct ThemeOpLog {
    QString id;
    QString action;
    QString digestBefore;
    QString digestAfter;
    QString baselineAction;
    bool hasOldManaged = false;
    StoredTheme oldManaged;
};

struct IniEditLog {
    QString key;
    bool present = true;
    bool hadKey = false;
    QString oldValue;
    QString newValue;
    bool changed = false;
    bool duplicate = false;
};

struct TxLog {
    QString id;
    QString type;
    QString themeId;
    QString createdAt;
    bool rolledBack = false;
    QList<ThemeOpLog> themeOps;
    QList<IniEditLog> iniEdits;
    QMap<QString, IniSlot> oldLastWritten;
    bool classicUiFileExisted = false;
    QStringList changedPaths;
};

struct StoreState {
    bool valid = true;
    QString error;
    QMap<QString, StoredTheme> themes;
    QMap<QString, IniSlot> lastWritten;
    QString classicUiDigest;
    QList<TxLog> transactions;
};

struct StoreEnv {
    FcitxFramework framework = FcitxFramework::Fcitx5;
    QString home;
    QString configHome;
    QString dataHome;
    QString fcitxConfigRoot;
    QString confDir;
    QString classicuiPath;
    QString fcitxDataRoot;
    QString themesRoot;
    QString stateRoot;
    QString baselinesRoot;
    QString backupsRoot;
    QString stagingRoot;
    QString statePath;
    QString stateSymlinkBase;
    QString stateSymlinkRel;
    QString configLabel;
    QString themeKey;
    QString darkThemeKey;
    QString useDarkThemeKey;
    QString defaultTheme;
    QString defaultDarkTheme;
    bool supportsDark = true;
    QStringList systemThemeDirs;
    QStringList blockers;
    QString dbusSessionAddress;
};

StoreEnv buildEnv(const XdgPaths &paths, FcitxFramework framework)
{
    StoreEnv e;
    e.framework = framework;
    const QProcessEnvironment &env = paths.environment();
    e.dbusSessionAddress = env.value(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"));
    e.home = paths.home();
    e.configHome = paths.configHome();
    e.dataHome = paths.dataHome();
    if (framework == FcitxFramework::Fcitx4) {
        e.fcitxConfigRoot = paths.configDir(QStringLiteral("fcitx"));
        e.confDir = e.fcitxConfigRoot + QStringLiteral("/conf");
        e.classicuiPath = e.confDir + QStringLiteral("/fcitx-classic-ui.config");
        e.fcitxDataRoot = paths.dataDir(QStringLiteral("fcitx"));
        e.themesRoot = e.fcitxConfigRoot + QStringLiteral("/skin");
        e.stateRoot = e.themesRoot + QStringLiteral("/.xiaobai-t9");
        e.configLabel = QStringLiteral("fcitx-classic-ui.config");
        e.themeKey = QStringLiteral("ClassicUI/SkinType");
        e.defaultTheme = QStringLiteral("default");
        e.defaultDarkTheme.clear();
        e.supportsDark = false;
        e.stateSymlinkBase = e.configHome;
        e.stateSymlinkRel = QStringLiteral("fcitx/skin/.xiaobai-t9/state.json");
        for (const QString &dir : paths.dataDirs()) {
            e.systemThemeDirs.append(dir + QStringLiteral("/fcitx/skin"));
        }
    } else {
        e.fcitxConfigRoot = paths.configDir(QStringLiteral("fcitx5"));
        e.confDir = e.fcitxConfigRoot + QStringLiteral("/conf");
        e.classicuiPath = e.confDir + QStringLiteral("/classicui.conf");
        e.fcitxDataRoot = paths.dataDir(QStringLiteral("fcitx5"));
        e.themesRoot = e.fcitxDataRoot + QStringLiteral("/themes");
        e.stateRoot = e.themesRoot + QStringLiteral("/.xiaobai-t9");
        e.configLabel = QStringLiteral("classicui.conf");
        e.themeKey = QStringLiteral("Theme");
        e.darkThemeKey = QStringLiteral("DarkTheme");
        e.useDarkThemeKey = QStringLiteral("UseDarkTheme");
        e.defaultTheme = QStringLiteral("default");
        e.defaultDarkTheme = QStringLiteral("default-dark");
        e.supportsDark = true;
        e.stateSymlinkBase = e.dataHome;
        e.stateSymlinkRel = QStringLiteral("fcitx5/themes/.xiaobai-t9/state.json");
        for (const QString &dir : paths.dataDirs()) {
            e.systemThemeDirs.append(dir + QStringLiteral("/fcitx5/themes"));
        }
    }
    e.baselinesRoot = e.stateRoot + QStringLiteral("/baselines");
    e.backupsRoot = e.stateRoot + QStringLiteral("/backups");
    e.stagingRoot = e.stateRoot + QStringLiteral("/staging");
    e.statePath = e.stateRoot + QStringLiteral("/state.json");

    if (framework == FcitxFramework::Unknown) {
        e.blockers.append(QStringLiteral("当前输入法框架无法识别，classicui 皮肤写入已禁用"));
    }
    const QString xdgConfig = env.value(QStringLiteral("XDG_CONFIG_HOME"));
    if (!xdgConfig.isEmpty() && !QDir::isAbsolutePath(xdgConfig)) {
        e.blockers.append(QStringLiteral("XDG_CONFIG_HOME 不是绝对路径，拒绝写入"));
    }
    const QString xdgData = env.value(QStringLiteral("XDG_DATA_HOME"));
    if (!xdgData.isEmpty() && !QDir::isAbsolutePath(xdgData)) {
        e.blockers.append(QStringLiteral("XDG_DATA_HOME 不是绝对路径，拒绝写入"));
    }
    if (e.home.isEmpty() || e.configHome.isEmpty() || e.dataHome.isEmpty()) {
        e.blockers.append(QStringLiteral("无法解析用户主目录或 XDG 目录，拒绝写入"));
    }
    if (!env.value(QStringLiteral("FCITX_CONFIG_HOME")).isEmpty()) {
        e.blockers.append(QStringLiteral("检测到 FCITX_CONFIG_HOME，%1 的实际位置无法确认，拒绝写入").arg(e.configLabel));
    }
    if (!env.value(QStringLiteral("FCITX_DATA_HOME")).isEmpty()) {
        e.blockers.append(QStringLiteral("检测到 FCITX_DATA_HOME，主题目录的实际位置无法确认，拒绝写入"));
    }
    if (framework == FcitxFramework::Fcitx4) {
        if (!e.configHome.isEmpty()) {
            for (const QString &rel :
                 {QStringLiteral("fcitx"), QStringLiteral("fcitx/conf"),
                  QStringLiteral("fcitx/conf/fcitx-classic-ui.config"), QStringLiteral("fcitx/skin"),
                  QStringLiteral("fcitx/skin/.xiaobai-t9"),
                  QStringLiteral("fcitx/skin/.xiaobai-t9/state.json")}) {
                if (pathHasSymlinkUnder(e.configHome, rel)) {
                    e.blockers.append(QStringLiteral("路径 %1/%2 包含符号链接，拒绝写入").arg(e.configHome, rel));
                }
            }
        }
    } else {
        if (!e.dataHome.isEmpty()) {
            for (const QString &rel :
                 {QStringLiteral("fcitx5"), QStringLiteral("fcitx5/themes"),
                  QStringLiteral("fcitx5/themes/.xiaobai-t9"),
                  QStringLiteral("fcitx5/themes/.xiaobai-t9/state.json")}) {
                if (pathHasSymlinkUnder(e.dataHome, rel)) {
                    e.blockers.append(QStringLiteral("路径 %1/%2 包含符号链接，拒绝写入").arg(e.dataHome, rel));
                }
            }
        }
        if (!e.configHome.isEmpty()) {
            for (const QString &rel : {QStringLiteral("fcitx5"), QStringLiteral("fcitx5/conf"),
                                       QStringLiteral("fcitx5/conf/classicui.conf")}) {
                if (pathHasSymlinkUnder(e.configHome, rel)) {
                    e.blockers.append(QStringLiteral("路径 %1/%2 包含符号链接，拒绝写入").arg(e.configHome, rel));
                }
            }
        }
    }
    return e;
}

// ---------------------------------------------------------------------------
// JSON 序列化 / 反序列化
// ---------------------------------------------------------------------------

QJsonObject recipeToJson(const SkinRoleRecipe &r)
{
    QJsonObject o;
    o.insert(QStringLiteral("shadow"), r.shadow);
    o.insert(QStringLiteral("shadowDx"), r.shadowDx);
    o.insert(QStringLiteral("shadowDy"), r.shadowDy);
    o.insert(QStringLiteral("shadowBlur"), r.shadowBlur);
    o.insert(QStringLiteral("shadowColor"), r.shadowColor);
    o.insert(QStringLiteral("radius"), r.radius);
    o.insert(QStringLiteral("borderWidth"), r.borderWidth);
    o.insert(QStringLiteral("fill"), r.fill);
    o.insert(QStringLiteral("border"), r.border);
    return o;
}

bool recipeFromJson(const QJsonObject &o, SkinRoleRecipe *r, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    if (!o.value(QStringLiteral("fill")).isString() || !o.value(QStringLiteral("border")).isString()) {
        return fail(QStringLiteral("缺少 fill/border 字段"));
    }
    SkinRoleRecipe tmp;
    bool ok = false;
    tmp.fill = SkinTheme::normalizeColor(o.value(QStringLiteral("fill")).toString(), &ok);
    if (!ok) {
        return fail(QStringLiteral("fill 颜色非法"));
    }
    tmp.border = SkinTheme::normalizeColor(o.value(QStringLiteral("border")).toString(), &ok);
    if (!ok) {
        return fail(QStringLiteral("border 颜色非法"));
    }
    tmp.shadow = o.value(QStringLiteral("shadow")).toBool(false);
    const QString shadowColor = o.value(QStringLiteral("shadowColor")).toString(QStringLiteral("#00000000"));
    tmp.shadowColor = SkinTheme::normalizeColor(shadowColor, &ok);
    if (!ok) {
        return fail(QStringLiteral("shadowColor 颜色非法"));
    }
    tmp.shadowDx = o.value(QStringLiteral("shadowDx")).toInt(0);
    tmp.shadowDy = o.value(QStringLiteral("shadowDy")).toInt(0);
    tmp.shadowBlur = o.value(QStringLiteral("shadowBlur")).toInt(0);
    tmp.radius = o.value(QStringLiteral("radius")).toInt(0);
    tmp.borderWidth = o.value(QStringLiteral("borderWidth")).toInt(0);
    QString verr;
    if (!validateRecipe(tmp, &verr)) {
        return fail(verr);
    }
    *r = tmp;
    return true;
}

QJsonObject modesToJson(const std::array<SkinImageMode, kSkinImageRoleCount> &modes)
{
    QJsonObject o;
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        o.insert(skinRoleId(role), skinImageModeId(modes[static_cast<size_t>(i)]));
    }
    return o;
}

bool modesFromJson(const QJsonObject &o, std::array<SkinImageMode, kSkinImageRoleCount> *modes, QString *error)
{
    std::array<SkinImageMode, kSkinImageRoleCount> result{};
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        const QString id = skinRoleId(role);
        SkinImageMode mode = SkinImageMode::Native;
        if (!o.value(id).isString() || !skinImageModeFromId(o.value(id).toString(), &mode)) {
            if (error) {
                *error = QStringLiteral("图片组 %1 的模式缺失或非法").arg(id);
            }
            return false;
        }
        result[static_cast<size_t>(i)] = mode;
    }
    *modes = result;
    return true;
}

QJsonObject recipesToJson(const SkinRecipeSet &set)
{
    QJsonObject o;
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        o.insert(skinRoleId(role), recipeToJson(set.roles[static_cast<size_t>(i)]));
    }
    return o;
}

bool recipesFromJson(const QJsonObject &o, SkinRecipeSet *set, QString *error)
{
    SkinRecipeSet result;
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        const QString id = skinRoleId(role);
        if (!o.value(id).isObject()) {
            if (error) {
                *error = QStringLiteral("图片组 %1 的配方缺失").arg(id);
            }
            return false;
        }
        QString rerr;
        if (!recipeFromJson(o.value(id).toObject(), &result.roles[static_cast<size_t>(i)], &rerr)) {
            if (error) {
                *error = QStringLiteral("图片组 %1 的配方非法：%2").arg(id, rerr);
            }
            return false;
        }
    }
    *set = result;
    return true;
}

QJsonObject storedThemeToJson(const StoredTheme &s)
{
    QJsonObject o;
    o.insert(QStringLiteral("origin"), s.origin);
    o.insert(QStringLiteral("presetId"), s.presetId);
    o.insert(QStringLiteral("family"), s.family);
    o.insert(QStringLiteral("dark"), s.dark);
    o.insert(QStringLiteral("digest"), s.digest);
    o.insert(QStringLiteral("updatedAt"), s.updatedAt);
    o.insert(QStringLiteral("modes"), modesToJson(s.modes));
    o.insert(QStringLiteral("recipes"), recipesToJson(s.recipes));
    QJsonObject baseline;
    baseline.insert(QStringLiteral("digest"), s.baselineDigest);
    baseline.insert(QStringLiteral("modes"), modesToJson(s.baselineModes));
    baseline.insert(QStringLiteral("recipes"), recipesToJson(s.baselineRecipes));
    o.insert(QStringLiteral("baseline"), baseline);
    return o;
}

bool storedThemeFromJson(const QJsonObject &o, StoredTheme *out, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    StoredTheme s;
    s.origin = o.value(QStringLiteral("origin")).toString();
    if (s.origin.isEmpty()) {
        return fail(QStringLiteral("缺少 origin"));
    }
    s.presetId = o.value(QStringLiteral("presetId")).toString();
    s.family = o.value(QStringLiteral("family")).toString();
    s.dark = o.value(QStringLiteral("dark")).toBool(false);
    s.digest = o.value(QStringLiteral("digest")).toString();
    s.updatedAt = o.value(QStringLiteral("updatedAt")).toString();
    if (!o.value(QStringLiteral("modes")).isObject() || !o.value(QStringLiteral("recipes")).isObject()) {
        return fail(QStringLiteral("缺少 modes/recipes"));
    }
    QString err;
    if (!modesFromJson(o.value(QStringLiteral("modes")).toObject(), &s.modes, &err)) {
        return fail(err);
    }
    if (!recipesFromJson(o.value(QStringLiteral("recipes")).toObject(), &s.recipes, &err)) {
        return fail(err);
    }
    const QJsonValue bv = o.value(QStringLiteral("baseline"));
    if (bv.isObject()) {
        const QJsonObject b = bv.toObject();
        s.baselineDigest = b.value(QStringLiteral("digest")).toString();
        if (b.value(QStringLiteral("modes")).isObject()) {
            modesFromJson(b.value(QStringLiteral("modes")).toObject(), &s.baselineModes, nullptr);
        }
        if (b.value(QStringLiteral("recipes")).isObject()) {
            recipesFromJson(b.value(QStringLiteral("recipes")).toObject(), &s.baselineRecipes, nullptr);
        }
    }
    *out = s;
    return true;
}

QJsonObject lastWrittenToJson(const QMap<QString, IniSlot> &map)
{
    QJsonObject o;
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        QJsonObject slot;
        slot.insert(QStringLiteral("present"), it.value().present);
        slot.insert(QStringLiteral("value"), it.value().value);
        o.insert(it.key(), slot);
    }
    return o;
}

bool lastWrittenFromJson(const QJsonObject &o, QMap<QString, IniSlot> *out, QString *error)
{
    QMap<QString, IniSlot> map;
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (!it.value().isObject()) {
            if (error) {
                *error = QStringLiteral("classicui 受管键 %1 的数据非法").arg(it.key());
            }
            return false;
        }
        const QJsonObject slot = it.value().toObject();
        IniSlot s;
        s.present = slot.value(QStringLiteral("present")).toBool(false);
        s.value = slot.value(QStringLiteral("value")).toString();
        map.insert(it.key(), s);
    }
    *out = map;
    return true;
}

QJsonObject iniEditToJson(const IniEditLog &e)
{
    QJsonObject o;
    o.insert(QStringLiteral("key"), e.key);
    o.insert(QStringLiteral("present"), e.present);
    o.insert(QStringLiteral("hadKey"), e.hadKey);
    o.insert(QStringLiteral("oldValue"), e.oldValue);
    o.insert(QStringLiteral("newValue"), e.newValue);
    o.insert(QStringLiteral("changed"), e.changed);
    o.insert(QStringLiteral("duplicate"), e.duplicate);
    return o;
}

bool iniEditFromJson(const QJsonObject &o, IniEditLog *e)
{
    e->key = o.value(QStringLiteral("key")).toString();
    if (e->key.isEmpty()) {
        return false;
    }
    e->present = o.value(QStringLiteral("present")).toBool(true);
    e->hadKey = o.value(QStringLiteral("hadKey")).toBool(false);
    e->oldValue = o.value(QStringLiteral("oldValue")).toString();
    e->newValue = o.value(QStringLiteral("newValue")).toString();
    e->changed = o.value(QStringLiteral("changed")).toBool(false);
    e->duplicate = o.value(QStringLiteral("duplicate")).toBool(false);
    return true;
}

QJsonObject txToJson(const TxLog &tx)
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), tx.id);
    o.insert(QStringLiteral("type"), tx.type);
    o.insert(QStringLiteral("themeId"), tx.themeId);
    o.insert(QStringLiteral("createdAt"), tx.createdAt);
    o.insert(QStringLiteral("rolledBack"), tx.rolledBack);
    QJsonArray ops;
    for (const ThemeOpLog &op : tx.themeOps) {
        QJsonObject oo;
        oo.insert(QStringLiteral("id"), op.id);
        oo.insert(QStringLiteral("action"), op.action);
        oo.insert(QStringLiteral("digestBefore"), op.digestBefore);
        oo.insert(QStringLiteral("digestAfter"), op.digestAfter);
        oo.insert(QStringLiteral("baselineAction"), op.baselineAction);
        if (op.hasOldManaged) {
            oo.insert(QStringLiteral("oldManaged"), storedThemeToJson(op.oldManaged));
        } else {
            oo.insert(QStringLiteral("oldManaged"), QJsonValue(QJsonValue::Null));
        }
        ops.append(oo);
    }
    o.insert(QStringLiteral("themeOps"), ops);
    QJsonArray edits;
    for (const IniEditLog &e : tx.iniEdits) {
        edits.append(iniEditToJson(e));
    }
    o.insert(QStringLiteral("iniEdits"), edits);
    o.insert(QStringLiteral("oldLastWritten"), lastWrittenToJson(tx.oldLastWritten));
    o.insert(QStringLiteral("classicUiFileExisted"), tx.classicUiFileExisted);
    QJsonArray paths;
    for (const QString &p : tx.changedPaths) {
        paths.append(p);
    }
    o.insert(QStringLiteral("changedPaths"), paths);
    return o;
}

bool txFromJson(const QJsonObject &o, TxLog *tx, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    TxLog t;
    t.id = o.value(QStringLiteral("id")).toString();
    if (t.id.isEmpty()) {
        return fail(QStringLiteral("事务缺少 ID"));
    }
    t.type = o.value(QStringLiteral("type")).toString();
    t.themeId = o.value(QStringLiteral("themeId")).toString();
    t.createdAt = o.value(QStringLiteral("createdAt")).toString();
    t.rolledBack = o.value(QStringLiteral("rolledBack")).toBool(false);
    if (!o.value(QStringLiteral("themeOps")).isArray() || !o.value(QStringLiteral("iniEdits")).isArray()) {
        return fail(QStringLiteral("事务字段缺失"));
    }
    for (const QJsonValue &v : o.value(QStringLiteral("themeOps")).toArray()) {
        if (!v.isObject()) {
            return fail(QStringLiteral("事务主题操作格式非法"));
        }
        const QJsonObject oo = v.toObject();
        ThemeOpLog op;
        op.id = oo.value(QStringLiteral("id")).toString();
        op.action = oo.value(QStringLiteral("action")).toString();
        op.digestBefore = oo.value(QStringLiteral("digestBefore")).toString();
        op.digestAfter = oo.value(QStringLiteral("digestAfter")).toString();
        op.baselineAction = oo.value(QStringLiteral("baselineAction")).toString(QStringLiteral("none"));
        if (op.id.isEmpty() || op.action.isEmpty()) {
            return fail(QStringLiteral("事务主题操作缺少 ID/动作"));
        }
        const QJsonValue old = oo.value(QStringLiteral("oldManaged"));
        if (old.isObject()) {
            QString err;
            if (!storedThemeFromJson(old.toObject(), &op.oldManaged, &err)) {
                return fail(QStringLiteral("事务主题旧状态非法：") + err);
            }
            op.hasOldManaged = true;
        }
        t.themeOps.append(op);
    }
    for (const QJsonValue &v : o.value(QStringLiteral("iniEdits")).toArray()) {
        if (!v.isObject()) {
            return fail(QStringLiteral("事务 INI 记录格式非法"));
        }
        IniEditLog e;
        if (!iniEditFromJson(v.toObject(), &e)) {
            return fail(QStringLiteral("事务 INI 记录非法"));
        }
        t.iniEdits.append(e);
    }
    if (!o.value(QStringLiteral("oldLastWritten")).isObject()
        || !lastWrittenFromJson(o.value(QStringLiteral("oldLastWritten")).toObject(), &t.oldLastWritten, error)) {
        return fail(QStringLiteral("事务 oldLastWritten 字段非法"));
    }
    t.classicUiFileExisted = o.value(QStringLiteral("classicUiFileExisted")).toBool(false);
    for (const QJsonValue &v : o.value(QStringLiteral("changedPaths")).toArray()) {
        t.changedPaths.append(v.toString());
    }
    *tx = t;
    return true;
}

QJsonObject stateToJson(const StoreState &state)
{
    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("xiaobai-t9-skin-state"));
    root.insert(QStringLiteral("version"), 1);
    QJsonObject themes;
    for (auto it = state.themes.constBegin(); it != state.themes.constEnd(); ++it) {
        themes.insert(it.key(), storedThemeToJson(it.value()));
    }
    root.insert(QStringLiteral("themes"), themes);
    QJsonObject classic;
    classic.insert(QStringLiteral("fileDigest"), state.classicUiDigest);
    classic.insert(QStringLiteral("lastWritten"), lastWrittenToJson(state.lastWritten));
    root.insert(QStringLiteral("classicui"), classic);
    QJsonArray txs;
    for (const TxLog &tx : state.transactions) {
        txs.append(txToJson(tx));
    }
    root.insert(QStringLiteral("transactions"), txs);
    return root;
}

bool loadState(const StoreEnv &env, StoreState *out, QString *error)
{
    *out = StoreState();
    if (env.statePath.isEmpty()) {
        return true;
    }
    if (!env.stateSymlinkBase.isEmpty() && pathHasSymlinkUnder(env.stateSymlinkBase, env.stateSymlinkRel)) {
        out->valid = false;
        out->error = QStringLiteral("状态路径包含符号链接");
        if (error) {
            *error = out->error;
        }
        return false;
    }
    const QFileInfo fi(env.statePath);
    if (!fi.exists()) {
        return true;
    }
    if (!fi.isFile()) {
        out->valid = false;
        out->error = QStringLiteral("状态文件不是常规文件");
        if (error) {
            *error = out->error;
        }
        return false;
    }
    QByteArray bytes;
    QString rerr;
    if (!readFileLimited(env.statePath, 16 * 1024 * 1024, &bytes, &rerr)) {
        out->valid = false;
        out->error = rerr;
        if (error) {
            *error = rerr;
        }
        return false;
    }
    QJsonParseError jerr;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &jerr);
    auto fail = [out, error](const QString &message) {
        out->valid = false;
        out->error = message;
        if (error) {
            *error = message;
        }
        return false;
    };
    if (jerr.error != QJsonParseError::NoError || !doc.isObject()) {
        return fail(QStringLiteral("state.json 不是有效 JSON：") + jerr.errorString());
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1String("xiaobai-t9-skin-state")) {
        return fail(QStringLiteral("state.json 的 format 不受支持"));
    }
    if (!root.value(QStringLiteral("version")).isDouble() || root.value(QStringLiteral("version")).toInt(-1) != 1) {
        return fail(QStringLiteral("state.json 的 version 不受支持"));
    }
    StoreState state;
    const QJsonValue themesV = root.value(QStringLiteral("themes"));
    if (!themesV.isObject()) {
        return fail(QStringLiteral("state.json 缺少 themes"));
    }
    const QJsonObject themesO = themesV.toObject();
    for (auto it = themesO.constBegin(); it != themesO.constEnd(); ++it) {
        QString verr;
        if (!skinIsValidThemeId(it.key(), &verr)) {
            return fail(QStringLiteral("state.json 中主题 ID 非法：%1").arg(it.key()));
        }
        if (!it.value().isObject()) {
            return fail(QStringLiteral("state.json 中主题 %1 的记录非法").arg(it.key()));
        }
        StoredTheme st;
        if (!storedThemeFromJson(it.value().toObject(), &st, &verr)) {
            return fail(QStringLiteral("state.json 中主题 %1 的记录非法：%2").arg(it.key(), verr));
        }
        state.themes.insert(it.key(), st);
    }
    const QJsonValue classicV = root.value(QStringLiteral("classicui"));
    if (classicV.isObject()) {
        const QJsonObject co = classicV.toObject();
        state.classicUiDigest = co.value(QStringLiteral("fileDigest")).toString();
        if (co.value(QStringLiteral("lastWritten")).isObject()) {
            QString lerr;
            if (!lastWrittenFromJson(co.value(QStringLiteral("lastWritten")).toObject(), &state.lastWritten, &lerr)) {
                return fail(QStringLiteral("state.json 中 classicui 记录非法：") + lerr);
            }
        }
    }
    const QJsonValue txsV = root.value(QStringLiteral("transactions"));
    if (!txsV.isUndefined() && !txsV.isArray()) {
        return fail(QStringLiteral("state.json 的 transactions 字段非法"));
    }
    for (const QJsonValue &v : txsV.toArray()) {
        if (!v.isObject()) {
            return fail(QStringLiteral("state.json 的事务记录非法"));
        }
        TxLog tx;
        QString terr;
        if (!txFromJson(v.toObject(), &tx, &terr)) {
            return fail(QStringLiteral("state.json 的事务记录非法：") + terr);
        }
        state.transactions.append(tx);
    }
    *out = state;
    return true;
}

// ---------------------------------------------------------------------------
// classicui.conf 读取
// ---------------------------------------------------------------------------

struct ClassicUi {
    bool exists = false;
    bool valid = true;
    QString label;
    QString error;
    QByteArray bytes;
    QMap<QString, QString> values;
    QStringList duplicates;
    QStringList warnings;
    bool hasTheme = false;
    bool hasDarkTheme = false;
    bool hasUseDarkTheme = false;
    QString theme = QStringLiteral("default");
    QString darkTheme;
    bool useDark = false;
};

ClassicUi readClassicUi(const StoreEnv &env)
{
    ClassicUi c;
    c.label = env.configLabel;
    c.theme = env.defaultTheme;
    c.darkTheme = env.defaultDarkTheme;
    const QString &path = env.classicuiPath;
    const QFileInfo fi(path);
    if (fi.isSymLink()) {
        c.exists = true;
        c.valid = false;
        c.error = QStringLiteral("%1 是符号链接，拒绝读写").arg(env.configLabel);
        return c;
    }
    if (!fi.exists()) {
        return c;
    }
    c.exists = true;
    if (!fi.isFile()) {
        c.valid = false;
        c.error = QStringLiteral("%1 不是常规文件").arg(env.configLabel);
        return c;
    }
    QByteArray bytes;
    QString err;
    if (!readFileLimited(path, 1024 * 1024, &bytes, &err)) {
        c.valid = false;
        c.error = err;
        return c;
    }
    c.bytes = bytes;
    QMap<QString, QString> values;
    QStringList dups;
    if (!SkinIni::parse(bytes, &values, &dups, &err)) {
        c.valid = false;
        c.error = err;
        return c;
    }
    c.values = values;
    c.duplicates = dups;
    for (const QString &dup : dups) {
        c.warnings.append(QStringLiteral("%1 中键 %2 重复定义，仅最后一项生效").arg(env.configLabel, dup));
    }
    c.hasTheme = values.contains(env.themeKey);
    if (c.hasTheme && !values.value(env.themeKey).trimmed().isEmpty()) {
        c.theme = values.value(env.themeKey).trimmed();
    }
    if (!env.darkThemeKey.isEmpty()) {
        c.hasDarkTheme = values.contains(env.darkThemeKey);
        if (c.hasDarkTheme && !values.value(env.darkThemeKey).trimmed().isEmpty()) {
            c.darkTheme = values.value(env.darkThemeKey).trimmed();
        }
        c.hasUseDarkTheme = values.contains(env.useDarkThemeKey);
        if (c.hasUseDarkTheme) {
            const QString raw = values.value(env.useDarkThemeKey).trimmed().toLower();
            if (raw == QLatin1String("true")) {
                c.useDark = true;
            } else if (raw == QLatin1String("false")) {
                c.useDark = false;
            } else {
                c.warnings.append(QStringLiteral("%1 的 UseDarkTheme 值 \"%2\" 非法，按 False 处理")
                                      .arg(env.configLabel, values.value(env.useDarkThemeKey)));
            }
        }
    }
    return c;
}

// ---------------------------------------------------------------------------
// 发现与解析
// ---------------------------------------------------------------------------

void inferFamilyDark(const QString &id, QString *family, QString *presetId, bool *dark)
{
    QString pid;
    QString fam;
    bool d = false;
    for (const SkinPresetInfo &p : skinPresets()) {
        if (p.id == id) {
            pid = p.id;
            fam = p.family;
            d = p.dark;
            break;
        }
    }
    if (pid.isEmpty()) {
        if (id.startsWith(QLatin1String("xiaobai-t9-qinglang"))) {
            fam = QStringLiteral("qinglang");
        } else if (id.startsWith(QLatin1String("xiaobai-t9-contrast"))) {
            fam = QStringLiteral("contrast");
        }
        d = id.endsWith(QLatin1String("-dark"));
    }
    if (family) {
        *family = fam;
    }
    if (presetId) {
        *presetId = pid;
    }
    if (dark) {
        *dark = d;
    }
}

struct DiscoveredTheme {
    QString id;
    QString dir;
    bool system = false;
    bool valid = false;
    QString error;
    QStringList warnings;
    SkinTheme theme;
    QString family;
    QString presetId;
    bool dark = false;
};

bool loadThemeConfigFromDir(const QString &dir, const QString &id, FcitxFramework framework, bool lenient,
                            SkinTheme *theme, QStringList *warnings, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    const QString canonicalPath = dir + QLatin1Char('/') + QStringLiteral("theme.conf");
    const QString fcitx4Path = dir + QLatin1Char('/') + QStringLiteral("fcitx_skin.conf");
    const QFileInfo canonicalFi(canonicalPath);
    const QFileInfo fcitx4Fi(fcitx4Path);
    const bool useCanonical =
        framework != FcitxFramework::Fcitx4 || canonicalFi.exists() || canonicalFi.isSymLink();
    const QString confPath = useCanonical ? canonicalPath : fcitx4Path;
    const QFileInfo cfi(confPath);
    if (cfi.isSymLink()) {
        return fail(QStringLiteral("%1 是符号链接").arg(cfi.fileName()));
    }
    if (!cfi.exists() || !cfi.isFile()) {
        if (framework == FcitxFramework::Fcitx4) {
            return fail(QStringLiteral("缺少 theme.conf 或 fcitx_skin.conf"));
        }
        return fail(QStringLiteral("缺少 theme.conf"));
    }
    QByteArray bytes;
    QString rerr;
    if (!readFileLimited(confPath, kMaxThemeConfBytes, &bytes, &rerr)) {
        return fail(rerr);
    }
    if (useCanonical) {
        QString perr;
        QStringList unknown;
        QStringList warn;
        if (!SkinTheme::parse(bytes, theme, &perr, &unknown, &warn, lenient)) {
            return fail(QStringLiteral("theme.conf 解析失败：") + perr);
        }
        if (warnings) {
            if (!unknown.isEmpty()) {
                warnings->append(QStringLiteral("已忽略未知键：") + unknown.join(QStringLiteral(", ")));
            }
            warnings->append(warn);
        }
        return true;
    }
    QString perr;
    QStringList warn;
    if (!parseFcitx4SkinConf(bytes, id, dir, theme, &perr, &warn)) {
        return fail(perr);
    }
    if (warnings) {
        warnings->append(warn);
    }
    return true;
}

DiscoveredTheme scanExternalTheme(const QString &dir, const QString &id, bool system, FcitxFramework framework)
{
    DiscoveredTheme d;
    d.id = id;
    d.dir = dir;
    d.system = system;
    QString err;
    QStringList warn;
    SkinTheme theme;
    if (!loadThemeConfigFromDir(dir, id, framework, true, &theme, &warn, &err)) {
        d.error = err;
    } else {
        d.warnings.append(warn);
        QString nerr;
        if (!theme.normalize(&nerr)) {
            d.error = nerr;
        } else {
            d.theme = theme;
            d.valid = true;
        }
    }
    inferFamilyDark(id, &d.family, &d.presetId, &d.dark);
    return d;
}

QList<DiscoveredTheme> discoverThemes(const StoreEnv &env, QStringList *warnings)
{
    QList<DiscoveredTheme> result;
    QSet<QString> seen;
    auto scanRoot = [&](const QString &root, bool system, QList<DiscoveredTheme> *out) {
        const QFileInfo ri(root);
        if (ri.isSymLink()) {
            if (warnings) {
                warnings->append(QStringLiteral("跳过符号链接的主题目录根：%1").arg(root));
            }
            return;
        }
        if (!ri.exists() || !ri.isDir()) {
            return;
        }
        const QFileInfoList entries =
            QDir(root).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                                     QDir::Name);
        for (const QFileInfo &fi : entries) {
            const QString name = fi.fileName();
            if (name.startsWith(QLatin1Char('.'))) {
                continue;
            }
            if (fi.isSymLink()) {
                if (warnings) {
                    warnings->append(QStringLiteral("跳过符号链接主题目录：%1").arg(fi.absoluteFilePath()));
                }
                continue;
            }
            if (!fi.isDir()) {
                continue;
            }
            if (!skinIsValidThemeId(name)) {
                if (warnings) {
                    warnings->append(QStringLiteral("忽略非法主题目录名：%1").arg(name));
                }
                continue;
            }
            if (seen.contains(name)) {
                continue;
            }
            seen.insert(name);
            out->append(scanExternalTheme(fi.absoluteFilePath(), name, system, env.framework));
        }
    };
    scanRoot(env.themesRoot, false, &result);
    for (const QString &root : env.systemThemeDirs) {
        scanRoot(root, true, &result);
    }
    return result;
}

struct ThemeDirSnapshot {
    bool exists = false;
    QString digest;
    QString error;
    QStringList warnings;
    bool parseOk = false;
    SkinTheme theme;
};

ThemeDirSnapshot snapshotThemeDir(const StoreEnv &env, const QString &id)
{
    ThemeDirSnapshot s;
    const QString dir = env.themesRoot + QLatin1Char('/') + id;
    const QFileInfo fi(dir);
    if (fi.isSymLink()) {
        s.exists = true;
        s.error = QStringLiteral("主题目录是符号链接");
        return s;
    }
    if (!fi.exists()) {
        return s;
    }
    s.exists = true;
    if (!fi.isDir()) {
        s.error = QStringLiteral("主题路径不是目录");
        return s;
    }
    QString derr;
    if (!computeDirDigest(dir, &s.digest, &derr)) {
        s.error = derr;
        return s;
    }
    QStringList warn;
    SkinTheme theme;
    QString err;
    if (!loadThemeConfigFromDir(dir, id, env.framework, true, &theme, &warn, &err)) {
        s.error = err;
        return s;
    }
    s.warnings.append(warn);
    QString nerr;
    if (!theme.normalize(&nerr)) {
        s.error = nerr;
        return s;
    }
    s.theme = theme;
    s.parseOk = true;
    return s;
}

struct ResolvedTheme {
    bool found = false;
    bool isPreset = false;
    bool managed = false;
    bool readOnly = true;
    QString id;
    QString dir;
    QString origin;
    QString family;
    QString presetId;
    bool dark = false;
    SkinTheme theme;
    SkinRecipeSet recipes{};
    std::array<SkinImageMode, kSkinImageRoleCount> modes{};
    QStringList warnings;
    QString error;
    StoredTheme stored;
};

ResolvedTheme resolveTheme(const StoreEnv &env, const StoreState &state, const QString &id)
{
    ResolvedTheme r;
    if (!skinIsValidThemeId(id)) {
        r.error = QStringLiteral("主题 ID 非法");
        return r;
    }
    if (state.themes.contains(id)) {
        r.found = true;
        r.managed = true;
        r.readOnly = false;
        r.id = id;
        r.dir = env.themesRoot + QLatin1Char('/') + id;
        r.stored = state.themes.value(id);
        r.origin = r.stored.origin;
        r.family = r.stored.family;
        r.presetId = r.stored.presetId;
        r.dark = r.stored.dark;
        r.modes = r.stored.modes;
        r.recipes = r.stored.recipes;
        const ThemeDirSnapshot snap = snapshotThemeDir(env, id);
        if (!snap.exists) {
            r.error = QStringLiteral("主题目录缺失");
        } else if (!snap.parseOk) {
            r.error = snap.error;
        } else {
            r.theme = snap.theme;
            r.warnings = snap.warnings;
        }
        return r;
    }
    SkinPresetInfo pinfo;
    if (skinFindPreset(id, &pinfo)) {
        r.found = true;
        r.isPreset = true;
        r.readOnly = true;
        r.id = id;
        r.origin = QStringLiteral("preset");
        r.family = pinfo.family;
        r.presetId = pinfo.id;
        r.dark = pinfo.dark;
        if (!skinPresetTheme(id, &r.theme, &r.recipes, &r.modes)) {
            r.found = false;
            r.error = QStringLiteral("预设定义无效");
        }
        return r;
    }
    // 外部：用户目录优先，其次系统目录（遇用户目录（无论是否有效）不再回退系统）。
    const QList<QPair<QString, bool>> roots = [&env]() {
        QList<QPair<QString, bool>> list;
        list.append(qMakePair(env.themesRoot, false));
        for (const QString &dir : env.systemThemeDirs) {
            list.append(qMakePair(dir, true));
        }
        return list;
    }();
    for (const auto &root : roots) {
        const QString dir = root.first + QLatin1Char('/') + id;
        const QFileInfo fi(dir);
        if (!fi.exists() && !fi.isSymLink()) {
            continue;
        }
        if (fi.isSymLink() || !fi.isDir()) {
            r.found = true;
            r.readOnly = true;
            r.id = id;
            r.dir = dir;
            r.origin = root.second ? QStringLiteral("system") : QStringLiteral("user");
            r.error = QStringLiteral("主题目录是符号链接或非常规目录");
            inferFamilyDark(id, &r.family, &r.presetId, &r.dark);
            return r;
        }
        const DiscoveredTheme d = scanExternalTheme(dir, id, root.second, env.framework);
        r.found = true;
        r.readOnly = true;
        r.id = id;
        r.dir = dir;
        r.origin = root.second ? QStringLiteral("system") : QStringLiteral("user");
        r.family = d.family;
        r.presetId = d.presetId;
        r.dark = d.dark;
        r.warnings = d.warnings;
        if (!d.valid) {
            r.error = d.error;
        } else {
            r.theme = d.theme;
            r.modes = skinInferModes(r.theme);
            r.recipes = skinInferRecipes(r.theme);
        }
        return r;
    }
    return r;
}

bool themeInstalled(const StoreEnv &env, const StoreState &state, const QString &id)
{
    if (state.themes.contains(id)) {
        const ThemeDirSnapshot snap = snapshotThemeDir(env, id);
        return snap.exists && snap.parseOk;
    }
    QList<QString> roots;
    roots.append(env.themesRoot);
    for (const QString &dir : env.systemThemeDirs) {
        roots.append(dir);
    }
    for (const QString &root : roots) {
        const QString dir = root + QLatin1Char('/') + id;
        const QFileInfo fi(dir);
        if (!fi.exists() && !fi.isSymLink()) {
            continue;
        }
        if (fi.isSymLink() || !fi.isDir()) {
            return false;
        }
        const DiscoveredTheme d = scanExternalTheme(dir, id, root != env.themesRoot, env.framework);
        return d.valid;
    }
    return false;
}

bool systemThemesContain(const StoreEnv &env, const QString &id)
{
    for (const QString &dir : env.systemThemeDirs) {
        if (pathExists(dir + QLatin1Char('/') + id)) {
            return true;
        }
    }
    return false;
}

bool idUnavailable(const StoreEnv &env, const StoreState &state, const QString &id)
{
    if (!skinIsValidThemeId(id)) {
        return true;
    }
    if (skinFindPreset(id, nullptr)) {
        return true;
    }
    if (state.themes.contains(id)) {
        return true;
    }
    if (pathExists(env.themesRoot + QLatin1Char('/') + id)) {
        return true;
    }
    if (systemThemesContain(env, id)) {
        return true;
    }
    return false;
}

QString allocateThemeId(const StoreEnv &env, const StoreState &state, const QString &base, bool copyStyle)
{
    QStringList candidates;
    if (copyStyle) {
        candidates.append(base + QStringLiteral("-copy"));
        for (int n = 2; n <= 200; ++n) {
            candidates.append(QStringLiteral("%1-copy-%2").arg(base).arg(n));
        }
    } else {
        candidates.append(base);
        for (int n = 2; n <= 200; ++n) {
            candidates.append(QStringLiteral("%1-%2").arg(base).arg(n));
        }
    }
    for (const QString &candidate : candidates) {
        if (candidate.size() <= 64 && !idUnavailable(env, state, candidate)) {
            return candidate;
        }
    }
    return QString();
}

QString makeTxId(const StoreEnv &env, const StoreState &state)
{
    for (int attempt = 0; attempt < 50; ++attempt) {
        const QString id = QStringLiteral("tx-%1-%2")
                               .arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMddHHmmsszzz")))
                               .arg(QRandomGenerator::global()->bounded(0x10000), 4, 16, QLatin1Char('0'));
        bool used = false;
        for (const TxLog &tx : state.transactions) {
            if (tx.id == id) {
                used = true;
                break;
            }
        }
        if (!used && !pathExists(env.backupsRoot + QLatin1Char('/') + id)
            && !pathExists(env.stagingRoot + QLatin1Char('/') + id)) {
            return id;
        }
    }
    return QStringLiteral("tx-%1-%2")
        .arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMddHHmmsszzz")))
        .arg(QRandomGenerator::global()->bounded(0x10000), 4, 16, QLatin1Char('0'));
}

// ---------------------------------------------------------------------------
// 图片组物化
// ---------------------------------------------------------------------------

bool setBoxValues(SkinTheme &theme, const QString &prefix, int left, int right, int top, int bottom)
{
    return theme.setValue(prefix + QStringLiteral("Left"), QString::number(left))
           && theme.setValue(prefix + QStringLiteral("Right"), QString::number(right))
           && theme.setValue(prefix + QStringLiteral("Top"), QString::number(top))
           && theme.setValue(prefix + QStringLiteral("Bottom"), QString::number(bottom));
}

/// 按模式把角色的可见字段写入主题：Native 仅清空 Image；Generated/Custom 写 Image、颜色与 9-slice 边距。
void applyRoleVisuals(SkinTheme &theme, SkinImageRole role, const SkinRoleRecipe &recipe, SkinImageMode mode,
                      const QString &imageName)
{
    const QString group = skinRoleGroupPath(role);
    if (mode == SkinImageMode::Native) {
        theme.setValue(skinRoleImageKey(role), QString());
        return;
    }
    theme.setValue(skinRoleImageKey(role), imageName);
    bool ok = false;
    if (role != SkinImageRole::PrevPage && role != SkinImageRole::NextPage) {
        theme.setValue(group + QStringLiteral("/Color"), SkinTheme::normalizeColor(recipe.fill, &ok));
        theme.setValue(group + QStringLiteral("/BorderColor"), SkinTheme::normalizeColor(recipe.border, &ok));
        theme.setValue(group + QStringLiteral("/BorderWidth"), QString::number(recipe.borderWidth));
    }
    const SkinRoleGeometry g = skinRoleGeometry(role, recipe);
    switch (role) {
    case SkinImageRole::Panel:
        setBoxValues(theme, group + QStringLiteral("/Margin/"), g.margin, g.margin, g.margin, g.margin);
        setBoxValues(theme, QStringLiteral("InputPanel/ShadowMargin/"), g.shadowL, g.shadowR, g.shadowT, g.shadowB);
        break;
    case SkinImageRole::Highlight:
    case SkinImageRole::MenuBackground:
    case SkinImageRole::MenuHighlight:
        setBoxValues(theme, group + QStringLiteral("/Margin/"), g.margin, g.margin, g.margin, g.margin);
        break;
    case SkinImageRole::PrevPage:
    case SkinImageRole::NextPage:
        setBoxValues(theme, group + QStringLiteral("/ClickMargin/"), 2, 2, 2, 2);
        break;
    case SkinImageRole::CheckBox:
    case SkinImageRole::SubMenu:
        break;
    }
}

struct RoleSource {
    SkinImageMode mode = SkinImageMode::Native;
    SkinRoleRecipe recipe{};
    QByteArray bytes;
    bool hasBytes = false;
};

struct MaterializeInput {
    SkinTheme theme;
    std::array<RoleSource, kSkinImageRoleCount> roles{};
    QString existingDir;
    FcitxFramework framework = FcitxFramework::Fcitx5;
};

void syncNativeRecipe(const SkinTheme &theme, SkinImageRole role, SkinRoleRecipe *recipe);

bool writeCompanionPng(const QString &dir, const QString &name, const QImage &image, QString *error)
{
    if (image.isNull()) {
        if (error) {
            *error = QStringLiteral("生成 fcitx4 配套图片失败：%1").arg(name);
        }
        return false;
    }
    QString encErr;
    const QByteArray bytes = skinEncodePng(image, &encErr);
    if (bytes.isEmpty()) {
        if (error) {
            *error = QStringLiteral("编码 fcitx4 配套图片失败：%1").arg(encErr);
        }
        return false;
    }
    return writeFileAtomic(dir + QLatin1Char('/') + name, bytes, perms0644(), error);
}

QImage solidIcon(const QString &colorHex, const QString &fallback, int size)
{
    bool ok = false;
    QString normalized = SkinTheme::normalizeColor(colorHex, &ok);
    if (!ok) {
        normalized = SkinTheme::normalizeColor(fallback, &ok);
    }
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    if (ok) {
        QColor color = SkinTheme::toColor(normalized);
        if (color.alpha() == 0) {
            color = QColor(255, 255, 255, 255);
        }
        image.fill(color);
    } else {
        image.fill(QColor(255, 255, 255, 255));
    }
    return image;
}

/// 为 fcitx4 生成 fcitx_skin.conf 及所需配套 PNG（复用主题已有图片，原生模式自动补图）。
bool writeFcitx4Companion(const SkinTheme &theme, const SkinRecipeSet &recipes,
                          const std::array<SkinImageMode, kSkinImageRoleCount> &modes,
                          const QString &dir, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    auto roleIndex = [](SkinImageRole role) { return static_cast<size_t>(role); };
    auto existingFile = [&dir](const QString &name) {
        if (name.isEmpty()) {
            return false;
        }
        const QFileInfo fi(dir + QLatin1Char('/') + name);
        return fi.isFile() && !fi.isSymLink();
    };
    Fcitx4SkinImages images;
    auto ensureRoleImage = [&](SkinImageRole role, const QString &companionName, int *width, int *height,
                               bool *generated, int *geometryMargin) -> QString {
        if (generated) {
            *generated = false;
        }
        const QString existing = theme.value(skinRoleImageKey(role));
        if (existingFile(existing)) {
            if (width && height) {
                const QImage image(dir + QLatin1Char('/') + existing);
                if (!image.isNull()) {
                    *width = image.width();
                    *height = image.height();
                }
            }
            return existing;
        }
        SkinRoleRecipe recipe = recipes.roles[roleIndex(role)];
        if (modes[roleIndex(role)] == SkinImageMode::Native) {
            syncNativeRecipe(theme, role, &recipe);
        }
        QString recipeErr;
        if (!validateRecipe(recipe, &recipeErr)) {
            fail(QStringLiteral("fcitx4 图片组 %1 配方非法：%2").arg(skinRoleId(role), recipeErr));
            return QString();
        }
        QImage image = skinGenerateRoleImage(role, recipe, &recipeErr);
        if (image.isNull()) {
            fail(QStringLiteral("生成 fcitx4 图片组 %1 失败：%2").arg(skinRoleId(role), recipeErr));
            return QString();
        }
        if (!writeCompanionPng(dir, companionName, image, error)) {
            return QString();
        }
        if (width && height) {
            *width = image.width();
            *height = image.height();
        }
        if (generated) {
            *generated = true;
        }
        if (geometryMargin) {
            *geometryMargin = skinRoleGeometry(role, recipe).margin;
        }
        return companionName;
    };
    auto themeBox = [&theme](const QString &group) {
        std::array<int, 4> box{};
        box[0] = theme.value(group + QStringLiteral("/Margin/Left")).toInt();
        box[1] = theme.value(group + QStringLiteral("/Margin/Right")).toInt();
        box[2] = theme.value(group + QStringLiteral("/Margin/Top")).toInt();
        box[3] = theme.value(group + QStringLiteral("/Margin/Bottom")).toInt();
        return box;
    };

    bool generated = false;
    int geometryMargin = 0;
    images.panel = ensureRoleImage(SkinImageRole::Panel, QStringLiteral("fcitx4-panel.png"), nullptr, nullptr,
                                   &generated, &geometryMargin);
    if (images.panel.isEmpty()) {
        return false;
    }
    if (generated) {
        images.panelLeft = images.panelRight = images.panelTop = images.panelBottom = geometryMargin;
    } else {
        const auto box = themeBox(QStringLiteral("InputPanel/Background"));
        images.panelLeft = box[0];
        images.panelRight = box[1];
        images.panelTop = box[2];
        images.panelBottom = box[3];
    }
    images.menuBackground = ensureRoleImage(SkinImageRole::MenuBackground, QStringLiteral("fcitx4-menu-bg.png"),
                                            nullptr, nullptr, &generated, &geometryMargin);
    if (images.menuBackground.isEmpty()) {
        return false;
    }
    if (generated) {
        images.menuLeft = images.menuRight = images.menuTop = images.menuBottom = geometryMargin;
    } else {
        const auto box = themeBox(QStringLiteral("Menu/Background"));
        images.menuLeft = box[0];
        images.menuRight = box[1];
        images.menuTop = box[2];
        images.menuBottom = box[3];
    }
    images.prev = ensureRoleImage(SkinImageRole::PrevPage, QStringLiteral("fcitx4-prev.png"), &images.prevWidth,
                                  &images.prevHeight, &generated, nullptr);
    if (images.prev.isEmpty()) {
        return false;
    }
    images.next = ensureRoleImage(SkinImageRole::NextPage, QStringLiteral("fcitx4-next.png"), &images.nextWidth,
                                  &images.nextHeight, &generated, nullptr);
    if (images.next.isEmpty()) {
        return false;
    }

    auto valueOr = [&theme](const char *path, const QString &fallback) {
        const QString value = theme.value(QString::fromLatin1(path));
        return value.trimmed().isEmpty() ? fallback : value;
    };
    const QString ink = valueOr("InputPanel/NormalColor", QStringLiteral("#000000ff"));
    const QString accent = valueOr("InputPanel/HighlightCandidateColor", QStringLiteral("#ffffffff"));
    const QString background = valueOr("InputPanel/Background/Color", QStringLiteral("#ffffffff"));
    const QString inkFallback = QStringLiteral("#000000ff");
    const QImage activeIcon = solidIcon(accent, QStringLiteral("#ffffffff"), 22);
    const QImage inactiveIcon = solidIcon(ink, inkFallback, 22);
    const QImage barImage = solidIcon(background, QStringLiteral("#ffffffff"), 8);
    if (!writeCompanionPng(dir, QStringLiteral("t9-active.png"), activeIcon, error)
        || !writeCompanionPng(dir, QStringLiteral("t9-inactive.png"), inactiveIcon, error)
        || !writeCompanionPng(dir, QStringLiteral("t9-inactive22.png"), inactiveIcon, error)
        || !writeCompanionPng(dir, QStringLiteral("t9-inactive24.png"),
                              solidIcon(ink, inkFallback, 24), error)
        || !writeCompanionPng(dir, QStringLiteral("t9-inactive32.png"),
                              solidIcon(ink, inkFallback, 32), error)
        || !writeCompanionPng(dir, QStringLiteral("t9-inactive48.png"),
                              solidIcon(ink, inkFallback, 48), error)
        || !writeCompanionPng(dir, QStringLiteral("t9-inactive64.png"),
                              solidIcon(ink, inkFallback, 64), error)
        || !writeCompanionPng(dir, QStringLiteral("t9-inactive96.png"),
                              solidIcon(ink, inkFallback, 96), error)
        || !writeCompanionPng(dir, QStringLiteral("t9-inactive128.png"),
                              solidIcon(ink, inkFallback, 128), error)
        || !writeCompanionPng(dir, QStringLiteral("t9-en.png"), inactiveIcon, error)
        || !writeCompanionPng(dir, QStringLiteral("t9-bar.png"), barImage, error)) {
        return false;
    }
    images.active = QStringLiteral("t9-active.png");
    images.inactive = QStringLiteral("t9-inactive.png");
    images.inactive22 = QStringLiteral("t9-inactive22.png");
    images.inactive24 = QStringLiteral("t9-inactive24.png");
    images.inactive32 = QStringLiteral("t9-inactive32.png");
    images.inactive48 = QStringLiteral("t9-inactive48.png");
    images.inactive64 = QStringLiteral("t9-inactive64.png");
    images.inactive96 = QStringLiteral("t9-inactive96.png");
    images.inactive128 = QStringLiteral("t9-inactive128.png");
    images.eng = QStringLiteral("t9-en.png");
    images.bar = QStringLiteral("t9-bar.png");

    const QByteArray skinConf = fcitx4SkinConf(theme, images);
    return writeFileAtomic(dir + QLatin1Char('/') + QStringLiteral("fcitx_skin.conf"), skinConf, perms0644(),
                           error);
}

/// 将（主题配置 + 八组图片模式）物化为完整的主题目录（theme.conf + PNG）于 stagingDir，返回目录摘要。
bool materializeTheme(const MaterializeInput &input, const QString &stagingDir, QString *digest, QString *error,
                      QStringList *warnings)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    SkinTheme theme = input.theme;
    QMap<QString, QByteArray> files;

    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        const RoleSource &source = input.roles[static_cast<size_t>(i)];
        QString recipeErr;
        if (!validateRecipe(source.recipe, &recipeErr)) {
            return fail(QStringLiteral("图片组 %1 配方非法：%2").arg(skinRoleId(role), recipeErr));
        }
        switch (source.mode) {
        case SkinImageMode::Native:
            applyRoleVisuals(theme, role, source.recipe, SkinImageMode::Native, QString());
            break;
        case SkinImageMode::Generated: {
            QImage image = skinGenerateRoleImage(role, source.recipe, &recipeErr);
            if (image.isNull()) {
                return fail(QStringLiteral("生成图片组 %1 失败：%2").arg(skinRoleId(role), recipeErr));
            }
            QString encErr;
            const QByteArray bytes = skinEncodePng(image, &encErr);
            if (bytes.isEmpty()) {
                return fail(QStringLiteral("编码图片组 %1 失败：%2").arg(skinRoleId(role), encErr));
            }
            QString pngErr;
            if (!skinValidatePngBytes(bytes, nullptr, &pngErr)) {
                return fail(QStringLiteral("生成图片组 %1 未通过 PNG 校验：%2").arg(skinRoleId(role), pngErr));
            }
            const QString fileName = skinRoleFileName(role);
            files.insert(fileName, bytes);
            applyRoleVisuals(theme, role, source.recipe, SkinImageMode::Generated, fileName);
            break;
        }
        case SkinImageMode::Custom: {
            QByteArray bytes;
            if (source.hasBytes) {
                bytes = source.bytes;
            } else {
                const QString fn = theme.value(skinRoleImageKey(role));
                if (fn.isEmpty() || input.existingDir.isEmpty()) {
                    return fail(QStringLiteral("图片组 %1 为自定义模式，但未提供图片，且主题目录中没有可沿用的 PNG")
                                    .arg(skinRoleId(role)));
                }
                if (!readThemePng(input.existingDir, fn, &bytes, &recipeErr)) {
                    return fail(QStringLiteral("图片组 %1 沿用现有图片失败：%2").arg(skinRoleId(role), recipeErr));
                }
            }
            QString pngErr;
            if (!skinValidatePngBytes(bytes, nullptr, &pngErr)) {
                return fail(QStringLiteral("自定义图片组 %1 未通过 PNG 校验：%2").arg(skinRoleId(role), pngErr));
            }
            const QString fileName =
                QStringLiteral("custom-%1-%2.png").arg(skinRoleId(role), sha256Hex(bytes).left(12));
            files.insert(fileName, bytes);
            applyRoleVisuals(theme, role, source.recipe, SkinImageMode::Custom, fileName);
            break;
        }
        }
    }

    // 沿用其它被引用的图片（Overlay、BlurMask、Menu/Separator 等）。
    for (const QString &fn : referencedImages(theme)) {
        if (files.contains(fn)) {
            continue;
        }
        QByteArray bytes;
        QString rerr;
        if (input.existingDir.isEmpty()) {
            return fail(QStringLiteral("主题引用的图片 %1 不在生成结果中，且来源目录为空").arg(fn));
        }
        if (!readThemePng(input.existingDir, fn, &bytes, &rerr)) {
            return fail(QStringLiteral("沿用被引用图片 %1 失败：%2").arg(fn, rerr));
        }
        files.insert(fn, bytes);
    }

    QString nerr;
    if (!theme.normalize(&nerr)) {
        return fail(QStringLiteral("主题规范化失败：") + nerr);
    }
    if (pathExists(stagingDir)) {
        removeTree(stagingDir);
    }
    if (!QDir().mkpath(stagingDir)) {
        return fail(QStringLiteral("无法创建暂存目录：%1").arg(stagingDir));
    }
    for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
        if (!isSafePngFileName(it.key())) {
            return fail(QStringLiteral("图片文件名非法：%1").arg(it.key()));
        }
        if (!writeFileAtomic(stagingDir + QLatin1Char('/') + it.key(), it.value(), perms0644(), error)) {
            return false;
        }
    }
    if (!writeFileAtomic(stagingDir + QLatin1Char('/') + QStringLiteral("theme.conf"), theme.serialize(),
                         perms0644(), error)) {
        return false;
    }
    if (input.framework == FcitxFramework::Fcitx4) {
        SkinRecipeSet recipes;
        std::array<SkinImageMode, kSkinImageRoleCount> modes{};
        for (int i = 0; i < kSkinImageRoleCount; ++i) {
            recipes.roles[static_cast<size_t>(i)] = input.roles[static_cast<size_t>(i)].recipe;
            modes[static_cast<size_t>(i)] = input.roles[static_cast<size_t>(i)].mode;
        }
        if (!writeFcitx4Companion(theme, recipes, modes, stagingDir, error)) {
            return false;
        }
    }
    if (!computeDirDigest(stagingDir, digest, error)) {
        return false;
    }
    Q_UNUSED(warnings);
    return true;
}

/// 从现有主题目录（严格解析 theme.conf + 校验引用 PNG）生成暂存目录（用于重置与导入）。
bool stageRawTheme(const QString &sourceDir, const QString &stagingDir, FcitxFramework framework,
                   const SkinRecipeSet *recipesIn, const std::array<SkinImageMode, kSkinImageRoleCount> *modesIn,
                   SkinTheme *themeOut, QString *digest, QStringList *warnings, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    const QString sourceId = QFileInfo(sourceDir).fileName();
    SkinTheme theme;
    QStringList warn;
    QString loadErr;
    if (!loadThemeConfigFromDir(sourceDir, sourceId, framework, false, &theme, &warn, &loadErr)) {
        return fail(loadErr);
    }
    if (warnings) {
        warnings->append(warn);
    }
    QString nerr;
    if (!theme.normalize(&nerr)) {
        return fail(QStringLiteral("主题规范化失败：") + nerr);
    }
    if (pathExists(stagingDir)) {
        removeTree(stagingDir);
    }
    if (!QDir().mkpath(stagingDir)) {
        return fail(QStringLiteral("无法创建暂存目录"));
    }
    for (const QString &fn : referencedImages(theme)) {
        QByteArray bytes;
        QString pngErr;
        if (!readThemePng(sourceDir, fn, &bytes, &pngErr)) {
            return fail(pngErr);
        }
        if (!writeFileAtomic(stagingDir + QLatin1Char('/') + fn, bytes, perms0644(), error)) {
            return false;
        }
    }
    if (!writeFileAtomic(stagingDir + QLatin1Char('/') + QStringLiteral("theme.conf"), theme.serialize(),
                         perms0644(), error)) {
        return false;
    }
    if (framework == FcitxFramework::Fcitx4) {
        const SkinRecipeSet inferredRecipes = skinInferRecipes(theme);
        const auto inferredModes = skinInferModes(theme);
        const SkinRecipeSet &recipes = recipesIn ? *recipesIn : inferredRecipes;
        const auto &modes = modesIn ? *modesIn : inferredModes;
        if (!writeFcitx4Companion(theme, recipes, modes, stagingDir, error)) {
            return false;
        }
    }
    if (!computeDirDigest(stagingDir, digest, error)) {
        return false;
    }
    if (themeOut) {
        *themeOut = theme;
    }
    return true;
}

// ---------------------------------------------------------------------------
// classicui INI 规划
// ---------------------------------------------------------------------------

struct IniRequest {
    QString key;
    bool present = true;
    QString value;
};

struct IniPlan {
    bool hasRequests = false;
    bool changed = false;
    QByteArray newContent;
    QList<IniEditLog> edits;
    QMap<QString, IniSlot> newLastWritten;
    QString digestAfter;
    QStringList warnings;
};

enum class IniPrepareStatus { Ok, Conflict, Error };

IniPrepareStatus prepareIniPlan(const ClassicUi &cui, const QList<IniRequest> &requests,
                                const QMap<QString, IniSlot> &lastWritten, bool force, IniPlan *out, QString *error)
{
    out->hasRequests = !requests.isEmpty();
    out->newLastWritten = lastWritten;
    if (requests.isEmpty()) {
        return IniPrepareStatus::Ok;
    }
    if (cui.exists && !cui.valid) {
        *error = QStringLiteral("%1 解析失败，无法安全写入：%2").arg(cui.label, cui.error);
        return IniPrepareStatus::Error;
    }
    QList<SkinIniChange> changes;
    for (const IniRequest &req : requests) {
        SkinIniChange c;
        c.key = req.key;
        c.present = req.present;
        c.value = req.value;
        changes.append(c);
        out->newLastWritten.insert(req.key, IniSlot{true, req.value});
    }
    const SkinIniPatchResult pr = SkinIni::patch(cui.bytes, changes);
    if (!pr.ok) {
        *error = QStringLiteral("修补 %1 失败：%2").arg(cui.label, pr.error);
        return IniPrepareStatus::Error;
    }
    out->newContent = pr.content;
    out->changed = (out->newContent != cui.bytes) || (!cui.exists && !out->newContent.isEmpty());
    out->edits.clear();
    for (const SkinIniEdit &e : pr.edits) {
        IniEditLog log;
        log.key = e.key;
        log.present = true;
        log.hadKey = e.hadKey;
        log.oldValue = e.oldValue;
        log.newValue = e.newValue;
        log.changed = e.changed && out->changed;
        log.duplicate = e.duplicate;
        out->edits.append(log);
    }
    out->warnings = pr.warnings;
    out->digestAfter = (cui.exists || !out->newContent.isEmpty()) ? sha256Prefixed(out->newContent) : QString();

    if (out->changed) {
        QStringList conflicts;
        for (const IniRequest &req : requests) {
            if (!lastWritten.contains(req.key)) {
                continue;
            }
            const IniSlot &slot = lastWritten.value(req.key);
            const bool curHas = cui.values.contains(req.key);
            const QString curVal = cui.values.value(req.key);
            if (slot.present != curHas || (slot.present && slot.value != curVal)) {
                conflicts.append(QStringLiteral("%1 的键 %2 已被外部修改（上次写入：%3；当前：%4）")
                                     .arg(cui.label, req.key,
                                          slot.present ? QStringLiteral("存在，值 \"%1\"").arg(slot.value)
                                                       : QStringLiteral("不存在"),
                                          curHas ? QStringLiteral("存在，值 \"%1\"").arg(curVal)
                                                 : QStringLiteral("不存在")));
            }
        }
        if (!conflicts.isEmpty() && !force) {
            *error = QStringLiteral("检测到外部修改，已中止且未写入任何内容：") + conflicts.join(QStringLiteral("；"));
            return IniPrepareStatus::Conflict;
        }
    }
    return IniPrepareStatus::Ok;
}

// ---------------------------------------------------------------------------
// 重载
// ---------------------------------------------------------------------------

SkinReloadResult defaultReloadClassicUi(const StoreEnv &env)
{
    SkinReloadResult r;
    const bool fcitx4 = env.framework == FcitxFramework::Fcitx4;
    const QString fw = fcitx4 ? QStringLiteral("fcitx4") : QStringLiteral("fcitx5");
    const QString explicitAddress = env.dbusSessionAddress.trimmed();
    const QString processAddress = qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS").trimmed();
    const bool useExplicitBus = !explicitAddress.isEmpty() && explicitAddress != processAddress;
    const QString connectionName = useExplicitBus
        ? QStringLiteral("t9-skin-reload-%1").arg(reinterpret_cast<quintptr>(QThread::currentThreadId()))
        : QString();
    QDBusConnection bus = useExplicitBus ? QDBusConnection::connectToBus(explicitAddress, connectionName)
                                         : QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (useExplicitBus)
            QDBusConnection::disconnectFromBus(connectionName);
        r.status = SkinReloadStatus::Skipped;
        r.detail = QStringLiteral("没有可用的 D-Bus 会话总线，未执行重载；配置已保存，将在 %1 下次加载时生效").arg(fw);
        return r;
    }
    // fcitx4 只重载经典界面 UI 插件，避免 ReloadConfig 触发 Rime 重建 userdb 锁冲突；
    // fcitx5 保持 classicui 插件级重载。
    const QString service = fcitx4 ? QStringLiteral("org.fcitx.Fcitx") : QStringLiteral("org.fcitx.Fcitx5");
    const QString objectPath = fcitx4 ? QStringLiteral("/inputmethod") : QStringLiteral("/controller");
    const QString interface = fcitx4 ? QStringLiteral("org.fcitx.Fcitx.InputMethod")
                                     : QStringLiteral("org.fcitx.Fcitx.Controller1");
    const QString addon = fcitx4 ? QStringLiteral("ui") : QStringLiteral("classicui");
    QDBusMessage msg = QDBusMessage::createMethodCall(service, objectPath, interface,
                                                       QStringLiteral("ReloadAddonConfig"));
    msg << addon;
    const QDBusMessage reply = bus.call(msg, QDBus::Block, 1500);
    if (useExplicitBus)
        QDBusConnection::disconnectFromBus(connectionName);
    if (reply.type() == QDBusMessage::ReplyMessage) {
        r.status = SkinReloadStatus::Reloaded;
        r.detail = QStringLiteral("%1 已重载 classicui 配置").arg(fw);
        return r;
    }
    if (reply.type() == QDBusMessage::ErrorMessage) {
        const QString name = reply.errorName();
        const QString text = reply.errorMessage();
        const bool noSession = name == QLatin1String("org.freedesktop.DBus.Error.ServiceUnknown")
                               || name.endsWith(QLatin1String("NameHasNoOwner"))
                               || name == QLatin1String("org.freedesktop.DBus.Error.NoReply")
                               || name.endsWith(QLatin1String("Timeout"))
                               || name.endsWith(QLatin1String("TimedOut"))
                               || name == QLatin1String("org.freedesktop.DBus.Error.Disconnected");
        if (noSession) {
            r.status = SkinReloadStatus::Unverified;
            r.detail = QStringLiteral("无法确认运行中的 %1 会话（%2），未执行重载；配置已保存，将在 %1 下次加载时生效")
                           .arg(fw, text.isEmpty() ? name : text);
        } else {
            r.status = SkinReloadStatus::Failed;
            r.detail = QStringLiteral("重载 %1 classicui 配置失败：%2").arg(fw, text.isEmpty() ? name : text);
        }
        return r;
    }
    r.status = SkinReloadStatus::Unverified;
    r.detail = QStringLiteral("未收到 %1 重载确认；配置已保存").arg(fw);
    return r;
}

// ---------------------------------------------------------------------------
// 提交与事务
// ---------------------------------------------------------------------------

struct PlanOp {
    QString id;
    QString action; // create / replace / delete
    QString stagedDir;
    QString digestBefore;
    QString digestAfter;
    QString baselineAction = QStringLiteral("none"); // none / created / moved
    StoredTheme newManaged;
    bool hasNew = false;
};

struct CommitPlan {
    QList<PlanOp> ops;
    bool hasIniRequests = false;
    bool iniChanged = false;
    QByteArray oldIniContent;
    bool oldIniExisted = false;
    QByteArray newIniContent;
    QString newIniDigest;
    QMap<QString, IniSlot> newLastWritten;
    QList<IniEditLog> iniEdits;
    bool reload = false;
    QStringList changedPaths;
};

void pruneOldTransactions(const StoreEnv &env, StoreState *state, QStringList *warnings)
{
    bool changed = false;
    while (state->transactions.size() > kMaxKeptTransactions
           || (state->transactions.size() > 1 && dirSize(env.backupsRoot) > kMaxBackupBytes)) {
        const TxLog oldest = state->transactions.takeFirst();
        removeTree(env.backupsRoot + QLatin1Char('/') + oldest.id);
        if (warnings) {
            warnings->append(QStringLiteral("已按保留策略（最近 %1 个事务 / %2 MiB）裁剪旧事务备份 %3")
                                 .arg(kMaxKeptTransactions)
                                 .arg(kMaxBackupBytes / (1024 * 1024))
                                 .arg(oldest.id));
        }
        changed = true;
    }
    if (!changed) {
        return;
    }
    QString err;
    if (!writeFileAtomic(env.statePath, QJsonDocument(stateToJson(*state)).toJson(QJsonDocument::Indented),
                         perms0600(), &err)) {
        if (warnings) {
            warnings->append(QStringLiteral("裁剪旧事务后写回状态文件失败：") + err);
        }
    }
}

SkinOperationResult executeCommit(const StoreEnv &env, const StoreState &oldState, const StoreState &newState,
                                  const CommitPlan &plan, const QString &txId, const SkinReloadHandler &handler)
{
    Q_UNUSED(oldState);
    SkinOperationResult res;
    auto fail = [&res, &env, &txId](const QString &message) {
        removeTree(env.stagingRoot + QLatin1Char('/') + txId);
        res.ok = false;
        res.error = message;
        return res;
    };
    const QString txDir = env.backupsRoot + QLatin1Char('/') + txId;
    if (!mkdirp(env.stateRoot) || !mkdirp(env.backupsRoot) || !mkdirp(env.stagingRoot) || !mkdirp(txDir)) {
        return fail(QStringLiteral("无法创建状态/备份目录：%1").arg(txDir));
    }
    QString err;
    // 备份旧 state.json
    const QFileInfo stateFi(env.statePath);
    if (stateFi.exists() && stateFi.isFile()) {
        QByteArray oldBytes;
        if (!readFileLimited(env.statePath, 16 * 1024 * 1024, &oldBytes, &err)) {
            return fail(QStringLiteral("备份旧状态文件失败：") + err);
        }
        if (!writeFileAtomic(txDir + QStringLiteral("/state.json"), oldBytes, perms0600(), &err)) {
            return fail(QStringLiteral("备份旧状态文件失败：") + err);
        }
    }
    // 备份旧 classicui.conf
    if (plan.oldIniExisted
        && !writeFileAtomic(txDir + QStringLiteral("/classicui.conf"), plan.oldIniContent, perms0600(), &err)) {
        return fail(QStringLiteral("备份 classicui.conf 失败：") + err);
    }

    QVector<std::function<void()>> undo;
    auto runUndo = [&undo]() {
        for (int i = undo.size() - 1; i >= 0; --i) {
            undo[i]();
        }
        undo.clear();
    };
    auto abortWith = [&](const QString &message) {
        runUndo();
        removeTree(txDir);
        return fail(message);
    };

    for (const PlanOp &op : plan.ops) {
        const QString cur = env.themesRoot + QLatin1Char('/') + op.id;
        const QString baseline = env.baselinesRoot + QLatin1Char('/') + op.id;
        if (op.action == QLatin1String("create")) {
            if (pathExists(cur)) {
                return abortWith(QStringLiteral("目标主题目录已存在：%1").arg(cur));
            }
            if (op.baselineAction == QLatin1String("created")) {
                if (!mkdirp(env.baselinesRoot) || !copyFlatTree(op.stagedDir, baseline, &err)) {
                    return abortWith(QStringLiteral("创建基线失败：") + (err.isEmpty() ? baseline : err));
                }
                undo.append([baseline]() { removeTree(baseline); });
            }
            if (!renamePath(op.stagedDir, cur, &err)) {
                return abortWith(QStringLiteral("换入主题失败：") + err);
            }
            undo.append([op, cur]() { renamePath(cur, op.stagedDir, nullptr); });
        } else if (op.action == QLatin1String("replace")) {
            if (pathExists(cur)) {
                if (!mkdirp(txDir + QStringLiteral("/themes"))) {
                    return abortWith(QStringLiteral("无法创建备份目录"));
                }
                const QString backupOld = txDir + QStringLiteral("/themes/") + op.id;
                if (!renamePath(cur, backupOld, &err)) {
                    return abortWith(QStringLiteral("备份旧主题失败：") + err);
                }
                undo.append([backupOld, cur]() { renamePath(backupOld, cur, nullptr); });
            }
            if (op.baselineAction == QLatin1String("moved")) {
                if (pathExists(baseline)) {
                    if (!mkdirp(txDir + QStringLiteral("/baseline"))) {
                        return abortWith(QStringLiteral("无法创建基线备份目录"));
                    }
                    const QString backupBaseline = txDir + QStringLiteral("/baseline/") + op.id;
                    if (!renamePath(baseline, backupBaseline, &err)) {
                        return abortWith(QStringLiteral("备份旧基线失败：") + err);
                    }
                    undo.append([backupBaseline, baseline]() { renamePath(backupBaseline, baseline, nullptr); });
                }
            }
            if (op.baselineAction == QLatin1String("created") || op.baselineAction == QLatin1String("moved")) {
                if (pathExists(baseline)) {
                    removeTree(baseline);
                }
                if (!mkdirp(env.baselinesRoot) || !copyFlatTree(op.stagedDir, baseline, &err)) {
                    return abortWith(QStringLiteral("创建新基线失败：") + (err.isEmpty() ? baseline : err));
                }
                undo.append([baseline]() { removeTree(baseline); });
            }
            if (!renamePath(op.stagedDir, cur, &err)) {
                return abortWith(QStringLiteral("换入主题失败：") + err);
            }
            undo.append([op, cur]() { renamePath(cur, op.stagedDir, nullptr); });
        } else if (op.action == QLatin1String("delete")) {
            if (pathExists(cur)) {
                if (!mkdirp(txDir + QStringLiteral("/deleted"))) {
                    return abortWith(QStringLiteral("无法创建删除备份目录"));
                }
                const QString backupOld = txDir + QStringLiteral("/deleted/") + op.id;
                if (!renamePath(cur, backupOld, &err)) {
                    return abortWith(QStringLiteral("备份待删除主题失败：") + err);
                }
                undo.append([backupOld, cur]() { renamePath(backupOld, cur, nullptr); });
            }
            if (op.baselineAction == QLatin1String("moved") && pathExists(baseline)) {
                if (!mkdirp(txDir + QStringLiteral("/baseline"))) {
                    return abortWith(QStringLiteral("无法创建基线备份目录"));
                }
                const QString backupBaseline = txDir + QStringLiteral("/baseline/") + op.id;
                if (!renamePath(baseline, backupBaseline, &err)) {
                    return abortWith(QStringLiteral("备份基线失败：") + err);
                }
                undo.append([backupBaseline, baseline]() { renamePath(backupBaseline, baseline, nullptr); });
            }
        }
    }

    if (plan.iniChanged) {
        QFileDevice::Permissions mode = perms0644();
        const QFileInfo iniFi(env.classicuiPath);
        if (plan.oldIniExisted && iniFi.exists()) {
            mode = iniFi.permissions();
        }
        if (!mkdirp(env.confDir) || !writeFileAtomic(env.classicuiPath, plan.newIniContent, mode, &err)) {
            return abortWith(QStringLiteral("写入 %1 失败：%2").arg(env.configLabel, err));
        }
        const QByteArray oldIni = plan.oldIniContent;
        const bool oldExisted = plan.oldIniExisted;
        const QString iniPath = env.classicuiPath;
        undo.append([iniPath, oldIni, oldExisted, mode]() {
            if (oldExisted) {
                writeFileAtomic(iniPath, oldIni, mode, nullptr);
            } else {
                QFile::remove(iniPath);
            }
        });
    }

    const QByteArray newStateBytes = QJsonDocument(stateToJson(newState)).toJson(QJsonDocument::Indented);
    if (!writeFileAtomic(env.statePath, newStateBytes, perms0600(), &err)) {
        return abortWith(QStringLiteral("写入状态文件失败：") + err);
    }
    undo.clear();

    StoreState pruned = newState;
    QStringList pruneWarnings;
    pruneOldTransactions(env, &pruned, &pruneWarnings);
    res.warnings.append(pruneWarnings);

    if (plan.reload) {
        res.reload = handler ? handler() : defaultReloadClassicUi(env);
        switch (res.reload.status) {
        case SkinReloadStatus::Failed:
            res.warnings.append(QStringLiteral("皮肤文件已保存，但 %1 重载失败：%2")
                                    .arg(env.framework == FcitxFramework::Fcitx4 ? QStringLiteral("fcitx4")
                                                                                   : QStringLiteral("fcitx5"),
                                         res.reload.detail));
            break;
        case SkinReloadStatus::Unverified:
            res.warnings.append(QStringLiteral("皮肤文件已保存，但无法确认 %1 已重载：%2")
                                    .arg(env.framework == FcitxFramework::Fcitx4 ? QStringLiteral("fcitx4")
                                                                                   : QStringLiteral("fcitx5"),
                                         res.reload.detail));
            break;
        case SkinReloadStatus::Skipped:
            res.warnings.append(QStringLiteral("皮肤文件已保存；未执行重载：") + res.reload.detail);
            break;
        default:
            break;
        }
    }
    removeTree(env.stagingRoot + QLatin1Char('/') + txId);
    res.ok = true;
    res.transactionId = txId;
    res.changedPaths = plan.changedPaths;
    return res;
}

SkinOperationResult finalizeOperation(const StoreEnv &env, const StoreState &state, const CommitPlan &plan,
                                      const QString &type, const QString &themeId, const QStringList &themeIds,
                                      const QString &txId, const SkinReloadHandler &handler)
{
    StoreState newState = state;
    for (const PlanOp &op : plan.ops) {
        if (op.action == QLatin1String("delete")) {
            newState.themes.remove(op.id);
        } else if (op.hasNew) {
            newState.themes.insert(op.id, op.newManaged);
        }
    }
    if (plan.hasIniRequests) {
        newState.lastWritten = plan.newLastWritten;
        newState.classicUiDigest = plan.newIniDigest;
    }
    TxLog tx;
    tx.id = txId;
    tx.type = type;
    tx.themeId = themeId;
    tx.createdAt = nowIsoUtc();
    tx.rolledBack = false;
    for (const PlanOp &op : plan.ops) {
        ThemeOpLog log;
        log.id = op.id;
        log.action = op.action;
        log.digestBefore = op.digestBefore;
        log.digestAfter = op.digestAfter;
        log.baselineAction = op.baselineAction;
        if (state.themes.contains(op.id)) {
            log.hasOldManaged = true;
            log.oldManaged = state.themes.value(op.id);
            if (op.action != QLatin1String("create")) {
                // 回滚后恢复的目录内容摘要就是 digestBefore（force 覆盖外部修改时也保持一致）。
                log.oldManaged.digest = op.digestBefore;
            }
        }
        tx.themeOps.append(log);
    }
    tx.iniEdits = plan.iniEdits;
    tx.oldLastWritten = state.lastWritten;
    tx.classicUiFileExisted = plan.oldIniExisted;
    QStringList paths;
    for (const PlanOp &op : plan.ops) {
        paths.append(env.themesRoot + QLatin1Char('/') + op.id);
        if (op.baselineAction != QLatin1String("none")) {
            paths.append(env.baselinesRoot + QLatin1Char('/') + op.id);
        }
    }
    if (plan.iniChanged) {
        paths.append(env.classicuiPath);
    }
    paths.append(env.statePath);
    tx.changedPaths = paths;
    newState.transactions.append(tx);

    CommitPlan commitPlan = plan;
    commitPlan.changedPaths = paths;
    SkinOperationResult res = executeCommit(env, state, newState, commitPlan, txId, handler);
    res.themeId = themeId;
    res.themeIds = themeIds;
    return res;
}

// ---------------------------------------------------------------------------
// 回滚
// ---------------------------------------------------------------------------

bool performSingleRollback(const StoreEnv &env, StoreState *state, const QString &txId, bool force,
                           const SkinReloadHandler &handler, SkinReloadResult *reloadOut, QStringList *warningsOut,
                           QStringList *changedPathsOut, QString *error, bool *conflict)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    int txIndex = -1;
    for (int i = 0; i < state->transactions.size(); ++i) {
        if (state->transactions[i].id == txId) {
            txIndex = i;
            break;
        }
    }
    if (txIndex < 0) {
        return fail(QStringLiteral("事务不存在：%1").arg(txId));
    }
    const TxLog tx = state->transactions.at(txIndex);
    if (tx.rolledBack) {
        return fail(QStringLiteral("事务已回滚：%1").arg(txId));
    }
    const ClassicUi cui = readClassicUi(env);
    if (cui.exists && !cui.valid) {
        return fail(QStringLiteral("%1 解析失败，无法安全回滚：%2").arg(env.configLabel, cui.error));
    }
    const QString txDir = env.backupsRoot + QLatin1Char('/') + txId;

    // 冲突预检
    QStringList conflicts;
    for (const IniEditLog &e : tx.iniEdits) {
        if (!e.changed) {
            continue;
        }
        const bool curHas = cui.values.contains(e.key);
        const QString curVal = cui.values.value(e.key);
        if (!curHas || curVal != e.newValue) {
            conflicts.append(QStringLiteral("%1 的键 %2 当前值已被外部修改（事务写入值：%3；当前：%4）")
                                 .arg(env.configLabel, e.key, e.newValue,
                                      curHas ? QStringLiteral("\"%1\"").arg(curVal) : QStringLiteral("不存在")));
        }
    }
    for (int i = tx.themeOps.size() - 1; i >= 0; --i) {
        const ThemeOpLog &op = tx.themeOps.at(i);
        const QString cur = env.themesRoot + QLatin1Char('/') + op.id;
        QString digestNow;
        QString derr;
        if (!computeDirDigest(cur, &digestNow, &derr)) {
            conflicts.append(QStringLiteral("主题目录 %1 无法安全操作：%2").arg(op.id, derr));
            continue;
        }
        if (op.action == QLatin1String("delete")) {
            if (!digestNow.isEmpty()) {
                conflicts.append(QStringLiteral("主题目录 %1 已被外部重新创建，无法安全回滚").arg(op.id));
            }
        } else if (digestNow != op.digestAfter) {
            conflicts.append(QStringLiteral("主题目录 %1 的内容与事务写入结果不一致（可能被外部修改）").arg(op.id));
        }
    }
    if (!conflicts.isEmpty() && !force) {
        if (conflict) {
            *conflict = true;
        }
        return fail(QStringLiteral("检测到外部修改，无法安全回滚：") + conflicts.join(QStringLiteral("；")));
    }

    QStringList changedPaths;
    QString err;
    // 1) 恢复 classicui.conf 受管键
    bool iniChanged = false;
    QList<SkinIniChange> changes;
    for (const IniEditLog &e : tx.iniEdits) {
        if (!e.changed) {
            continue;
        }
        SkinIniChange c;
        c.key = e.key;
        c.present = e.hadKey;
        c.value = e.oldValue;
        changes.append(c);
    }
    if (!changes.isEmpty()) {
        const SkinIniPatchResult pr = SkinIni::patch(cui.bytes, changes);
        if (!pr.ok) {
            return fail(QStringLiteral("恢复 %1 失败：%2").arg(env.configLabel, pr.error));
        }
        if (!tx.classicUiFileExisted && pr.content.isEmpty()) {
            if (cui.exists) {
                if (!QFile::remove(env.classicuiPath)) {
                    return fail(QStringLiteral("无法删除恢复后的空 %1").arg(env.configLabel));
                }
                iniChanged = true;
                changedPaths.append(env.classicuiPath);
            }
        } else if (pr.content != cui.bytes || !cui.exists) {
            QFileDevice::Permissions mode = perms0644();
            const QFileInfo iniFi(env.classicuiPath);
            if (cui.exists && iniFi.exists()) {
                mode = iniFi.permissions();
            }
            if (!mkdirp(env.confDir) || !writeFileAtomic(env.classicuiPath, pr.content, mode, &err)) {
                return fail(QStringLiteral("恢复 %1 失败：%2").arg(env.configLabel, err));
            }
            iniChanged = true;
            changedPaths.append(env.classicuiPath);
        }
    }

    // 2) 逆序恢复主题目录与基线
    for (int i = tx.themeOps.size() - 1; i >= 0; --i) {
        const ThemeOpLog &op = tx.themeOps.at(i);
        const QString cur = env.themesRoot + QLatin1Char('/') + op.id;
        const QString backupOld = txDir + (op.action == QLatin1String("delete") ? QStringLiteral("/deleted/")
                                                                                 : QStringLiteral("/themes/"))
                                            + op.id;
        if (pathExists(cur)) {
            const QString rolledDir = txDir + QStringLiteral("/rolledback/") + op.id;
            if (!mkdirp(txDir + QStringLiteral("/rolledback")) || !renamePath(cur, rolledDir, &err)) {
                return fail(QStringLiteral("回滚主题 %1 失败：%2").arg(op.id, err));
            }
        }
        if (op.action != QLatin1String("create") && pathExists(backupOld)) {
            if (!mkdirp(env.themesRoot) || !renamePath(backupOld, cur, &err)) {
                return fail(QStringLiteral("回滚主题 %1 失败：%2").arg(op.id, err));
            }
        }
        const QString baseline = env.baselinesRoot + QLatin1Char('/') + op.id;
        if (op.baselineAction == QLatin1String("created")) {
            if (pathExists(baseline)) {
                const QString rolledBaseline = txDir + QStringLiteral("/rolledback-baseline/") + op.id;
                if (!mkdirp(txDir + QStringLiteral("/rolledback-baseline"))
                    || !renamePath(baseline, rolledBaseline, &err)) {
                    return fail(QStringLiteral("回滚基线 %1 失败：%2").arg(op.id, err));
                }
            }
        } else if (op.baselineAction == QLatin1String("moved")) {
            if (pathExists(baseline)) {
                const QString rolledBaseline = txDir + QStringLiteral("/rolledback-baseline/") + op.id;
                if (!mkdirp(txDir + QStringLiteral("/rolledback-baseline"))
                    || !renamePath(baseline, rolledBaseline, &err)) {
                    return fail(QStringLiteral("回滚基线 %1 失败：%2").arg(op.id, err));
                }
            }
            const QString backupBaseline = txDir + QStringLiteral("/baseline/") + op.id;
            if (pathExists(backupBaseline)) {
                if (!mkdirp(env.baselinesRoot) || !renamePath(backupBaseline, baseline, &err)) {
                    return fail(QStringLiteral("回滚基线 %1 失败：%2").arg(op.id, err));
                }
            }
        }
        if (op.hasOldManaged) {
            state->themes.insert(op.id, op.oldManaged);
        } else {
            state->themes.remove(op.id);
        }
        changedPaths.append(env.themesRoot + QLatin1Char('/') + op.id);
        if (op.baselineAction != QLatin1String("none")) {
            changedPaths.append(env.baselinesRoot + QLatin1Char('/') + op.id);
        }
    }

    // 3) 恢复状态
    state->lastWritten = tx.oldLastWritten;
    {
        const ClassicUi after = readClassicUi(env);
        if (after.exists && after.valid) {
            state->classicUiDigest = sha256Prefixed(after.bytes);
        } else {
            state->classicUiDigest.clear();
        }
    }
    state->transactions[txIndex].rolledBack = true;
    if (!writeFileAtomic(env.statePath, QJsonDocument(stateToJson(*state)).toJson(QJsonDocument::Indented),
                         perms0600(), &err)) {
        return fail(QStringLiteral("写回状态文件失败：") + err);
    }
    changedPaths.append(env.statePath);
    if (changedPathsOut) {
        *changedPathsOut = changedPaths;
    }
    if (iniChanged) {
        const SkinReloadResult rr = handler ? handler() : defaultReloadClassicUi(env);
        if (reloadOut) {
            *reloadOut = rr;
        }
        if (warningsOut) {
            const QString fw = env.framework == FcitxFramework::Fcitx4 ? QStringLiteral("fcitx4")
                                                                       : QStringLiteral("fcitx5");
            if (rr.status == SkinReloadStatus::Failed) {
                warningsOut->append(QStringLiteral("回滚已写入，但 %1 重载失败：%2").arg(fw, rr.detail));
            } else if (rr.status == SkinReloadStatus::Unverified) {
                warningsOut->append(QStringLiteral("回滚已写入，但无法确认 %1 已重载：%2").arg(fw, rr.detail));
            } else if (rr.status == SkinReloadStatus::Skipped) {
                warningsOut->append(QStringLiteral("回滚已写入；未执行重载：") + rr.detail);
            }
        }
    }
    return true;
}

} // namespace

// ===========================================================================
// SkinStore 公共方法
// ===========================================================================

SkinStore::SkinStore(const XdgPaths &paths, FcitxFramework framework) : paths_(paths), framework_(framework) {}

void SkinStore::setReloadHandler(SkinReloadHandler handler)
{
    reloadHandler_ = std::move(handler);
}

QString SkinStore::themesRoot() const
{
    return buildEnv(paths_, framework_).themesRoot;
}

QString SkinStore::stateRoot() const
{
    return buildEnv(paths_, framework_).stateRoot;
}

QString SkinStore::classicuiPath() const
{
    return buildEnv(paths_, framework_).classicuiPath;
}

QStringList SkinStore::writeBlockers() const
{
    StoreEnv env = buildEnv(paths_, framework_);
    QStringList blockers = env.blockers;
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        blockers.append(QStringLiteral("状态文件损坏：") + err);
    }
    return blockers;
}

SkinLibrary SkinStore::library() const
{
    StoreEnv env = buildEnv(paths_, framework_);
    StoreState state;
    QString stateErr;
    const bool stateOk = loadState(env, &state, &stateErr);
    const ClassicUi cui = readClassicUi(env);
    SkinLibrary lib;
    lib.presets = skinPresets();
    lib.classicuiPresent = cui.exists;
    lib.classicuiValid = cui.valid;
    lib.classicuiError = cui.error;
    lib.classicuiWarnings = cui.warnings;

    if (stateOk) {
        const QStringList ids = state.themes.keys();
        for (const QString &id : ids) {
            const StoredTheme &st = state.themes.value(id);
            const ThemeDirSnapshot snap = snapshotThemeDir(env, id);
            SkinThemeEntry e;
            e.id = id;
            e.source = SkinThemeSource::Managed;
            e.origin = st.origin;
            e.presetId = st.presetId;
            e.family = st.family;
            e.dark = st.dark;
            e.managed = true;
            e.readOnly = false;
            const bool externalChanged = snap.digest != st.digest;
            e.externalChanged = externalChanged;
            e.complete = snap.exists && snap.parseOk;
            if (!snap.exists) {
                e.error = QStringLiteral("主题目录缺失");
            } else if (!snap.parseOk) {
                e.error = snap.error;
            }
            e.warnings = snap.warnings;
            if (externalChanged) {
                e.warnings.append(QStringLiteral("主题目录内容与登记摘要不一致（可能被外部修改）"));
                lib.hasExternalChanges = true;
            }
            const QString name = snap.parseOk ? snap.theme.value(QStringLiteral("Metadata/Name")) : QString();
            const QString nameZh = snap.parseOk ? snap.theme.value(QStringLiteral("Metadata/Name[zh_CN]")) : QString();
            e.name = name.trimmed().isEmpty() ? id : name;
            e.nameZh = nameZh.trimmed().isEmpty() ? e.name : nameZh;
            e.description = snap.parseOk ? snap.theme.value(QStringLiteral("Metadata/Description")) : QString();
            e.descriptionZh = snap.parseOk ? snap.theme.value(QStringLiteral("Metadata/Description[zh_CN]")) : QString();
            e.active = cui.valid && cui.theme == id;
            e.activeDark = env.supportsDark && cui.valid && cui.darkTheme == id;
            lib.themes.append(e);
        }
    }
    QStringList discWarn;
    const QList<DiscoveredTheme> discovered = discoverThemes(env, &discWarn);
    lib.warnings.append(discWarn);
    for (const DiscoveredTheme &d : discovered) {
        if (stateOk && state.themes.contains(d.id)) {
            continue;
        }
        SkinThemeEntry e;
        e.id = d.id;
        e.source = d.system ? SkinThemeSource::System : SkinThemeSource::User;
        e.origin = d.system ? QStringLiteral("system") : QStringLiteral("user");
        e.presetId = d.presetId;
        e.family = d.family;
        e.dark = d.dark;
        e.managed = false;
        e.readOnly = true;
        e.complete = d.valid;
        e.error = d.error;
        e.warnings = d.warnings;
        const QString name = d.valid ? d.theme.value(QStringLiteral("Metadata/Name")) : QString();
        const QString nameZh = d.valid ? d.theme.value(QStringLiteral("Metadata/Name[zh_CN]")) : QString();
        e.name = name.trimmed().isEmpty() ? d.id : name;
        e.nameZh = nameZh.trimmed().isEmpty() ? e.name : nameZh;
        e.description = d.valid ? d.theme.value(QStringLiteral("Metadata/Description")) : QString();
        e.descriptionZh = d.valid ? d.theme.value(QStringLiteral("Metadata/Description[zh_CN]")) : QString();
        e.active = cui.valid && cui.theme == d.id;
        e.activeDark = env.supportsDark && cui.valid && cui.darkTheme == d.id;
        lib.themes.append(e);
    }

    if (cui.valid) {
        lib.activeTheme = cui.theme;
        lib.activeDarkTheme = env.supportsDark ? cui.darkTheme : QString();
        lib.useDarkTheme = env.supportsDark && cui.useDark;
        QSet<QString> known;
        for (const SkinThemeEntry &e : lib.themes) {
            known.insert(e.id);
        }
        if (cui.theme != env.defaultTheme && !cui.theme.isEmpty() && !known.contains(cui.theme)) {
            lib.warnings.append(
                QStringLiteral("%1 引用的主题 \"%2\" 未找到（fcitx 将回退默认样式）").arg(env.configLabel, cui.theme));
        }
        if (env.supportsDark && cui.useDark && cui.darkTheme != env.defaultDarkTheme && !cui.darkTheme.isEmpty()
            && !known.contains(cui.darkTheme)) {
            lib.warnings.append(
                QStringLiteral("%1 引用的深色主题 \"%2\" 未找到（fcitx 将回退默认样式）")
                    .arg(env.configLabel, cui.darkTheme));
        }
    } else {
        lib.warnings.append(QStringLiteral("%1 无法解析：%2").arg(env.configLabel, cui.error));
    }

    // classicui.conf 中由本库写入的受管键若被外部修改/删除，同样视为外部变更（写操作会拒绝静默覆盖）。
    if (stateOk && cui.valid) {
        for (auto it = state.lastWritten.constBegin(); it != state.lastWritten.constEnd(); ++it) {
            const QString &key = it.key();
            const IniSlot &slot = it.value();
            const bool curHas = cui.values.contains(key);
            const QString curVal = cui.values.value(key);
            if (slot.present != curHas || (slot.present && slot.value != curVal)) {
                lib.hasExternalChanges = true;
                lib.warnings.append(QStringLiteral("%1 的键 %2 已被外部修改（上次写入：%3；当前：%4）")
                                        .arg(env.configLabel, key,
                                             slot.present ? QStringLiteral("存在，值 \"%1\"").arg(slot.value)
                                                          : QStringLiteral("不存在"),
                                             curHas ? QStringLiteral("存在，值 \"%1\"").arg(curVal)
                                                    : QStringLiteral("不存在")));
            }
        }
    }

    lib.blockers = env.blockers;
    if (!stateOk) {
        lib.blockers.append(QStringLiteral("状态文件损坏：") + stateErr);
        lib.warnings.append(QStringLiteral("状态文件损坏：") + stateErr);
    }
    lib.writable = lib.blockers.isEmpty();
    return lib;
}

SkinThemeDataResult SkinStore::themeData(const QString &themeId) const
{
    SkinThemeDataResult out;
    out.themeId = themeId;
    StoreEnv env = buildEnv(paths_, framework_);
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        out.error = QStringLiteral("状态文件损坏：") + err;
        return out;
    }
    const ResolvedTheme rt = resolveTheme(env, state, themeId);
    if (!rt.found) {
        out.error = QStringLiteral("主题不存在：") + themeId;
        return out;
    }
    out.managed = rt.managed;
    out.readOnly = rt.readOnly;
    out.origin = rt.origin;
    out.path = rt.dir;
    out.warnings = rt.warnings;
    if (!rt.error.isEmpty()) {
        out.error = rt.error;
        return out;
    }
    out.theme = rt.theme;
    out.recipes = rt.recipes;
    out.modes = rt.modes;
    if (!rt.dir.isEmpty()) {
        for (const QString &fn : referencedImages(rt.theme)) {
            const QFileInfo fi(rt.dir + QLatin1Char('/') + fn);
            if (fi.exists() && fi.isFile() && !fi.isSymLink()) {
                out.pngFiles.append(fn);
            }
        }
    }
    if (rt.managed) {
        QString digest;
        QString derr;
        if (!computeDirDigest(rt.dir, &digest, &derr) || digest != state.themes.value(themeId).digest) {
            out.externalChanged = true;
            out.warnings.append(QStringLiteral("主题目录内容与登记摘要不一致（可能被外部修改）"));
        }
    }
    out.ok = true;
    return out;
}

SkinDraftResult SkinStore::loadDraft(const QString &themeId) const
{
    SkinDraftResult out;
    StoreEnv env = buildEnv(paths_, framework_);
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        out.error = QStringLiteral("状态文件损坏：") + err;
        return out;
    }
    if (!state.themes.contains(themeId)) {
        if (skinFindPreset(themeId, nullptr)) {
            out.error = QStringLiteral("内置预设不是受管主题，请先应用或复制后再编辑");
        } else {
            out.error = QStringLiteral("仅受管主题可编辑（外部/系统主题请先复制为受管主题）");
        }
        return out;
    }
    const ResolvedTheme rt = resolveTheme(env, state, themeId);
    if (!rt.found) {
        out.error = QStringLiteral("主题不存在：") + themeId;
        return out;
    }
    if (!rt.error.isEmpty()) {
        out.error = rt.error;
        return out;
    }
    out.draft.theme = rt.theme;
    out.draft.recipes = rt.recipes;
    out.draft.modes = rt.modes;
    out.warnings = rt.warnings;
    QString digest;
    QString derr;
    if (!computeDirDigest(rt.dir, &digest, &derr) || digest != state.themes.value(themeId).digest) {
        out.externalChanged = true;
        out.warnings.append(QStringLiteral("主题目录内容与登记摘要不一致（可能被外部修改）"));
    }
    out.ok = true;
    return out;
}

QList<SkinTransactionInfo> SkinStore::transactions() const
{
    QList<SkinTransactionInfo> list;
    StoreEnv env = buildEnv(paths_, framework_);
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        return list;
    }
    for (int i = state.transactions.size() - 1; i >= 0; --i) {
        const TxLog &tx = state.transactions.at(i);
        SkinTransactionInfo info;
        info.id = tx.id;
        info.type = tx.type;
        info.themeId = tx.themeId;
        info.createdAt = tx.createdAt;
        info.rolledBack = tx.rolledBack;
        info.changedPaths = tx.changedPaths;
        for (const ThemeOpLog &op : tx.themeOps) {
            info.themeIds.append(op.id);
        }
        list.append(info);
    }
    return list;
}

// ----- 预设应用 -----

SkinOperationResult SkinStore::applyPreset(const QString &presetOrFamily, SkinPresetApplyMode mode, bool force)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    if (!env.blockers.isEmpty()) {
        res.error = QStringLiteral("无法写入：") + env.blockers.join(QStringLiteral("；"));
        return res;
    }
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    const ClassicUi cui = readClassicUi(env);
    if (cui.exists && !cui.valid) {
        res.error = QStringLiteral("%1 解析失败，无法安全写入：%2").arg(env.configLabel, cui.error);
        return res;
    }
    QString family = presetOrFamily.trimmed();
    SkinPresetInfo pinfo;
    if (skinFindPreset(family, &pinfo)) {
        family = pinfo.family;
    }
    if (family != QLatin1String("qinglang") && family != QLatin1String("contrast")) {
        res.error = QStringLiteral("未知的预设或预设族：") + presetOrFamily;
        return res;
    }
    const QString lightPreset = QStringLiteral("xiaobai-t9-%1-light").arg(family);
    const QString darkPreset = QStringLiteral("xiaobai-t9-%1-dark").arg(family);
    QStringList presetIds;
    if (!env.supportsDark) {
        presetIds << (mode == SkinPresetApplyMode::DarkOnly ? darkPreset : lightPreset);
    } else if (mode == SkinPresetApplyMode::Paired) {
        presetIds << lightPreset << darkPreset;
    } else if (mode == SkinPresetApplyMode::LightOnly) {
        presetIds << lightPreset;
    } else {
        presetIds << darkPreset;
    }

    const QString txId = makeTxId(env, state);
    const QString stagingTx = env.stagingRoot + QLatin1Char('/') + txId;
    auto cleanupStaging = [&stagingTx]() { removeTree(stagingTx); };

    QList<PlanOp> ops;
    QStringList targets;
    QMap<QString, QString> targetByPreset;
    QStringList warnings;
    const QString txStamp = nowIsoUtc();

    for (const QString &presetId : presetIds) {
        SkinTheme ptheme;
        SkinRecipeSet precipes;
        std::array<SkinImageMode, kSkinImageRoleCount> pmodes{};
        if (!skinPresetTheme(presetId, &ptheme, &precipes, &pmodes)) {
            cleanupStaging();
            res.error = QStringLiteral("预设定义无效：") + presetId;
            return res;
        }
        QString targetId;
        bool hasOld = false;
        StoredTheme old;
        if (state.themes.contains(presetId)) {
            const StoredTheme &cand = state.themes.value(presetId);
            if (cand.origin == QLatin1String("preset") && cand.presetId == presetId) {
                targetId = presetId;
                hasOld = true;
                old = cand;
            }
        }
        if (targetId.isEmpty()) {
            if (state.themes.contains(presetId) || pathExists(env.themesRoot + QLatin1Char('/') + presetId)
                || systemThemesContain(env, presetId)) {
                targetId = allocateThemeId(env, state, presetId, false);
                if (targetId.isEmpty()) {
                    cleanupStaging();
                    res.error = QStringLiteral("无法为预设分配空闲主题 ID");
                    return res;
                }
                warnings.append(QStringLiteral("规范主题 ID \"%1\" 已被占用，预设已物化为 \"%2\"").arg(presetId, targetId));
            } else {
                targetId = presetId;
            }
        }
        const QString targetDir = env.themesRoot + QLatin1Char('/') + targetId;
        QString digestBefore;
        QString derr;
        if (!computeDirDigest(targetDir, &digestBefore, &derr)) {
            cleanupStaging();
            res.error = QStringLiteral("无法校验主题目录：") + derr;
            return res;
        }
        if (hasOld && digestBefore != old.digest && !force) {
            cleanupStaging();
            res.conflict = true;
            res.error = QStringLiteral("检测到外部修改，已中止且未写入任何内容：主题目录 %1 的内容与登记摘要不一致（可能被外部修改）")
                            .arg(targetId);
            return res;
        }
        MaterializeInput mi;
        mi.framework = env.framework;
        mi.theme = ptheme;
        for (int i = 0; i < kSkinImageRoleCount; ++i) {
            mi.roles[static_cast<size_t>(i)].mode = pmodes[static_cast<size_t>(i)];
            mi.roles[static_cast<size_t>(i)].recipe = precipes.roles[static_cast<size_t>(i)];
        }
        const QString stagedDir = stagingTx + QLatin1Char('/') + targetId;
        QString stagedDigest;
        if (!materializeTheme(mi, stagedDir, &stagedDigest, &err, nullptr)) {
            cleanupStaging();
            res.error = err;
            return res;
        }
        const bool baselineExists = QFileInfo(env.baselinesRoot + QLatin1Char('/') + targetId + QStringLiteral("/theme.conf")).exists();
        if (hasOld && digestBefore == old.digest && old.digest == stagedDigest
            && old.origin == QLatin1String("preset") && old.presetId == presetId
            && old.baselineDigest == stagedDigest && baselineExists) {
            removeTree(stagedDir);
            targetByPreset.insert(presetId, targetId);
            targets.append(targetId);
            continue;
        }
        PlanOp op;
        op.id = targetId;
        op.action = hasOld ? QStringLiteral("replace") : QStringLiteral("create");
        op.stagedDir = stagedDir;
        op.digestBefore = digestBefore;
        op.digestAfter = stagedDigest;
        StoredTheme nm;
        nm.origin = QStringLiteral("preset");
        nm.presetId = presetId;
        nm.family = family;
        nm.dark = (presetId == darkPreset);
        nm.digest = stagedDigest;
        nm.updatedAt = txStamp;
        nm.modes = pmodes;
        nm.recipes = precipes;
        if (!hasOld) {
            op.baselineAction = QStringLiteral("created");
            nm.baselineDigest = stagedDigest;
            nm.baselineModes = pmodes;
            nm.baselineRecipes = precipes;
        } else if (old.baselineDigest == stagedDigest && baselineExists) {
            op.baselineAction = QStringLiteral("none");
            nm.baselineDigest = old.baselineDigest;
            nm.baselineModes = old.baselineModes;
            nm.baselineRecipes = old.baselineRecipes;
        } else {
            op.baselineAction = QStringLiteral("moved");
            nm.baselineDigest = stagedDigest;
            nm.baselineModes = pmodes;
            nm.baselineRecipes = precipes;
        }
        op.newManaged = nm;
        op.hasNew = true;
        ops.append(op);
        targetByPreset.insert(presetId, targetId);
        targets.append(targetId);
    }

    QList<IniRequest> reqs;
    QString themeTarget;
    bool anyActive = false;
    if (!env.supportsDark) {
        themeTarget = targetByPreset.value(mode == SkinPresetApplyMode::DarkOnly ? darkPreset : lightPreset);
        reqs << IniRequest{env.themeKey, true, themeTarget};
    } else if (mode == SkinPresetApplyMode::Paired) {
        themeTarget = targetByPreset.value(lightPreset);
        reqs << IniRequest{env.themeKey, true, themeTarget};
        reqs << IniRequest{env.darkThemeKey, true, targetByPreset.value(darkPreset)};
        reqs << IniRequest{env.useDarkThemeKey, true, QStringLiteral("True")};
    } else if (mode == SkinPresetApplyMode::LightOnly) {
        themeTarget = targetByPreset.value(lightPreset);
        reqs << IniRequest{env.themeKey, true, themeTarget};
        reqs << IniRequest{env.useDarkThemeKey, true, QStringLiteral("False")};
    } else {
        themeTarget = targetByPreset.value(darkPreset);
        reqs << IniRequest{env.themeKey, true, themeTarget};
        reqs << IniRequest{env.useDarkThemeKey, true, QStringLiteral("False")};
    }
    IniPlan ini;
    QString iniErr;
    const IniPrepareStatus st = prepareIniPlan(cui, reqs, state.lastWritten, force, &ini, &iniErr);
    if (st == IniPrepareStatus::Error) {
        cleanupStaging();
        res.error = iniErr;
        return res;
    }
    if (st == IniPrepareStatus::Conflict) {
        cleanupStaging();
        res.conflict = true;
        res.error = iniErr;
        return res;
    }
    for (const PlanOp &op : ops) {
        if (cui.valid && (cui.theme == op.id || (env.supportsDark && cui.useDark && cui.darkTheme == op.id))) {
            anyActive = true;
        }
    }
    if (ops.isEmpty() && !ini.changed && sameIniSlots(ini.newLastWritten, state.lastWritten)) {
        // 完全无变化：不记录事务、不重写状态/配置、不重载。
        cleanupStaging();
        res.ok = true;
        res.themeId = themeTarget;
        res.themeIds = targets;
        if (warnings.isEmpty()) {
            res.warnings.append(QStringLiteral("主题已处于当前绑定，无需写入"));
        } else {
            res.warnings.append(warnings);
        }
        return res;
    }
    CommitPlan plan;
    plan.ops = ops;
    plan.hasIniRequests = ini.hasRequests;
    plan.iniChanged = ini.changed;
    plan.oldIniContent = cui.bytes;
    plan.oldIniExisted = cui.exists;
    plan.newIniContent = ini.newContent;
    plan.newIniDigest = ini.digestAfter;
    plan.newLastWritten = ini.newLastWritten;
    plan.iniEdits = ini.edits;
    plan.reload = ini.changed || (anyActive && !ops.isEmpty());

    res = finalizeOperation(env, state, plan, QStringLiteral("apply-preset"), themeTarget, targets, txId,
                            reloadHandler_);
    res.warnings.append(warnings);
    if (res.ok) {
        res.themeId = themeTarget;
        res.themeIds = targets;
    }
    return res;
}

// ----- 应用主题 -----

SkinOperationResult SkinStore::applyTheme(const QString &themeId, bool force)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    if (!env.blockers.isEmpty()) {
        res.error = QStringLiteral("无法写入：") + env.blockers.join(QStringLiteral("；"));
        return res;
    }
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    const ClassicUi cui = readClassicUi(env);
    if (cui.exists && !cui.valid) {
        res.error = QStringLiteral("%1 解析失败，无法安全写入：%2").arg(env.configLabel, cui.error);
        return res;
    }
    if (!skinIsValidThemeId(themeId)) {
        res.error = QStringLiteral("主题 ID 非法：") + themeId;
        return res;
    }
    const ResolvedTheme rt = resolveTheme(env, state, themeId);
    if (!rt.found) {
        res.error = QStringLiteral("主题不存在：") + themeId;
        return res;
    }
    if (!rt.error.isEmpty()) {
        res.error = QStringLiteral("主题不可用：") + rt.error;
        return res;
    }
    if (rt.isPreset) {
        res.error = QStringLiteral("预设 \"%1\" 尚未物化为磁盘主题，请先应用或复制预设").arg(themeId);
        return res;
    }
    QList<IniRequest> reqs;
    reqs << IniRequest{env.themeKey, true, themeId};
    if (env.supportsDark) {
        reqs << IniRequest{env.useDarkThemeKey, true, QStringLiteral("False")};
    }
    IniPlan ini;
    QString iniErr;
    const IniPrepareStatus st = prepareIniPlan(cui, reqs, state.lastWritten, force, &ini, &iniErr);
    if (st == IniPrepareStatus::Error) {
        res.error = iniErr;
        return res;
    }
    if (st == IniPrepareStatus::Conflict) {
        res.conflict = true;
        res.error = iniErr;
        return res;
    }
    CommitPlan plan;
    plan.hasIniRequests = ini.hasRequests;
    plan.iniChanged = ini.changed;
    plan.oldIniContent = cui.bytes;
    plan.oldIniExisted = cui.exists;
    plan.newIniContent = ini.newContent;
    plan.newIniDigest = ini.digestAfter;
    plan.newLastWritten = ini.newLastWritten;
    plan.iniEdits = ini.edits;
    plan.reload = ini.changed;
    const QString txId = makeTxId(env, state);
    res = finalizeOperation(env, state, plan, QStringLiteral("apply-theme"), themeId, QStringList{themeId}, txId,
                            reloadHandler_);
    if (res.ok && !ini.changed) {
        res.warnings.append(QStringLiteral("主题已处于当前绑定，无需写入"));
    }
    return res;
}

SkinOperationResult SkinStore::applyThemePair(const QString &lightThemeId, const QString &darkThemeId, bool force)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    if (!env.blockers.isEmpty()) {
        res.error = QStringLiteral("无法写入：") + env.blockers.join(QStringLiteral("；"));
        return res;
    }
    if (!env.supportsDark) {
        res.error = QStringLiteral("当前 fcitx4 基线仅支持单个皮肤，不支持深浅色配对");
        return res;
    }
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    const ClassicUi cui = readClassicUi(env);
    if (cui.exists && !cui.valid) {
        res.error = QStringLiteral("%1 解析失败，无法安全写入：%2").arg(env.configLabel, cui.error);
        return res;
    }
    for (const QString &id : {lightThemeId, darkThemeId}) {
        if (!skinIsValidThemeId(id)) {
            res.error = QStringLiteral("主题 ID 非法：") + id;
            return res;
        }
        const ResolvedTheme rt = resolveTheme(env, state, id);
        if (!rt.found) {
            res.error = QStringLiteral("主题不存在：") + id;
            return res;
        }
        if (!rt.error.isEmpty()) {
            res.error = QStringLiteral("主题不可用（%1）：%2").arg(id, rt.error);
            return res;
        }
        if (rt.isPreset) {
            res.error = QStringLiteral("预设 \"%1\" 尚未物化为磁盘主题，请先应用或复制预设").arg(id);
            return res;
        }
    }
    QList<IniRequest> reqs;
    reqs << IniRequest{env.themeKey, true, lightThemeId};
    reqs << IniRequest{env.darkThemeKey, true, darkThemeId};
    reqs << IniRequest{env.useDarkThemeKey, true, QStringLiteral("True")};
    IniPlan ini;
    QString iniErr;
    const IniPrepareStatus st = prepareIniPlan(cui, reqs, state.lastWritten, force, &ini, &iniErr);
    if (st == IniPrepareStatus::Error) {
        res.error = iniErr;
        return res;
    }
    if (st == IniPrepareStatus::Conflict) {
        res.conflict = true;
        res.error = iniErr;
        return res;
    }
    CommitPlan plan;
    plan.hasIniRequests = ini.hasRequests;
    plan.iniChanged = ini.changed;
    plan.oldIniContent = cui.bytes;
    plan.oldIniExisted = cui.exists;
    plan.newIniContent = ini.newContent;
    plan.newIniDigest = ini.digestAfter;
    plan.newLastWritten = ini.newLastWritten;
    plan.iniEdits = ini.edits;
    plan.reload = ini.changed;
    const QString txId = makeTxId(env, state);
    res = finalizeOperation(env, state, plan, QStringLiteral("apply-theme-pair"), lightThemeId,
                            QStringList{lightThemeId, darkThemeId}, txId, reloadHandler_);
    return res;
}

// ----- 复制 -----

SkinOperationResult SkinStore::copyTheme(const QString &sourceId, const QString &displayName, bool apply, bool force)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    if (!env.blockers.isEmpty()) {
        res.error = QStringLiteral("无法写入：") + env.blockers.join(QStringLiteral("；"));
        return res;
    }
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    const ClassicUi cui = readClassicUi(env);
    if (cui.exists && !cui.valid) {
        res.error = QStringLiteral("%1 解析失败，无法安全写入：%2").arg(env.configLabel, cui.error);
        return res;
    }
    const ResolvedTheme rt = resolveTheme(env, state, sourceId);
    if (!rt.found) {
        res.error = QStringLiteral("来源主题不存在：") + sourceId;
        return res;
    }
    if (!rt.error.isEmpty()) {
        res.error = QStringLiteral("来源主题不可用：") + rt.error;
        return res;
    }
    const QString txId = makeTxId(env, state);
    const QString stagingTx = env.stagingRoot + QLatin1Char('/') + txId;
    auto cleanupStaging = [&stagingTx]() { removeTree(stagingTx); };

    const QString newId = allocateThemeId(env, state, sanitizeThemeIdBase(rt.id), true);
    if (newId.isEmpty()) {
        res.error = QStringLiteral("无法分配新的主题 ID");
        return res;
    }
    QString enBase = rt.theme.value(QStringLiteral("Metadata/Name")).trimmed();
    if (enBase.isEmpty()) {
        enBase = rt.id;
    }
    QString zhBase = rt.theme.value(QStringLiteral("Metadata/Name[zh_CN]")).trimmed();
    if (zhBase.isEmpty()) {
        zhBase = enBase;
    }
    const QString requestedName = displayName.trimmed();
    const QString newEn = requestedName.isEmpty() ? enBase + QStringLiteral(" Copy") : requestedName;
    const QString newZh = requestedName.isEmpty() ? zhBase + QStringLiteral(" 副本") : requestedName;

    MaterializeInput mi;
    mi.framework = env.framework;
    mi.theme = rt.theme;
    mi.existingDir = rt.dir;
    mi.theme.setValue(QStringLiteral("Metadata/Name"), newEn);
    mi.theme.setValue(QStringLiteral("Metadata/Name[zh_CN]"), newZh);
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        RoleSource &src = mi.roles[static_cast<size_t>(i)];
        src.mode = rt.modes[static_cast<size_t>(i)];
        src.recipe = rt.recipes.roles[static_cast<size_t>(i)];
        if (src.mode == SkinImageMode::Custom) {
            if (rt.dir.isEmpty()) {
                cleanupStaging();
                res.error = QStringLiteral("自定义图片组 %1 缺少来源主题目录").arg(skinRoleId(role));
                return res;
            }
            const QString fn = rt.theme.value(skinRoleImageKey(role));
            QByteArray bytes;
            QString rerr;
            if (!readThemePng(rt.dir, fn, &bytes, &rerr)) {
                cleanupStaging();
                res.error = QStringLiteral("读取来源图片组 %1 失败：%2").arg(skinRoleId(role), rerr);
                return res;
            }
            src.bytes = bytes;
            src.hasBytes = true;
        }
    }
    const QString stagedDir = stagingTx + QLatin1Char('/') + newId;
    QString stagedDigest;
    QStringList warnings;
    if (!materializeTheme(mi, stagedDir, &stagedDigest, &err, &warnings)) {
        cleanupStaging();
        res.error = err;
        return res;
    }

    PlanOp op;
    op.id = newId;
    op.action = QStringLiteral("create");
    op.stagedDir = stagedDir;
    op.digestBefore = QString();
    op.digestAfter = stagedDigest;
    op.baselineAction = QStringLiteral("created");
    StoredTheme nm;
    nm.origin = QStringLiteral("custom");
    nm.presetId = rt.presetId;
    nm.family = rt.family;
    nm.dark = rt.dark;
    nm.digest = stagedDigest;
    nm.updatedAt = nowIsoUtc();
    nm.modes = rt.modes;
    nm.recipes = rt.recipes;
    nm.baselineDigest = stagedDigest;
    nm.baselineModes = rt.modes;
    nm.baselineRecipes = rt.recipes;
    op.newManaged = nm;
    op.hasNew = true;

    QList<IniRequest> reqs;
    if (apply) {
        reqs << IniRequest{env.themeKey, true, newId};
        if (env.supportsDark) {
            reqs << IniRequest{env.useDarkThemeKey, true, QStringLiteral("False")};
        }
    }
    IniPlan ini;
    QString iniErr;
    const IniPrepareStatus st = prepareIniPlan(cui, reqs, state.lastWritten, force, &ini, &iniErr);
    if (st == IniPrepareStatus::Error) {
        cleanupStaging();
        res.error = iniErr;
        return res;
    }
    if (st == IniPrepareStatus::Conflict) {
        cleanupStaging();
        res.conflict = true;
        res.error = iniErr;
        return res;
    }
    CommitPlan plan;
    plan.ops.append(op);
    plan.hasIniRequests = ini.hasRequests;
    plan.iniChanged = ini.changed;
    plan.oldIniContent = cui.bytes;
    plan.oldIniExisted = cui.exists;
    plan.newIniContent = ini.newContent;
    plan.newIniDigest = ini.digestAfter;
    plan.newLastWritten = ini.newLastWritten;
    plan.iniEdits = ini.edits;
    plan.reload = ini.changed;
    res = finalizeOperation(env, state, plan, QStringLiteral("copy"), newId, QStringList{newId}, txId,
                            reloadHandler_);
    res.warnings.append(warnings);
    if (res.ok) {
        res.themeId = newId;
        res.themeIds = QStringList{newId};
    }
    return res;
}

// ----- 删除 -----

namespace {

bool resolveRebindTarget(const StoreEnv &env, const StoreState &state, const StoredTheme &old,
                         const QString &deletedId, bool darkSlot, QString *target)
{
    QString family = old.family;
    if (family.isEmpty() && !old.presetId.isEmpty()) {
        SkinPresetInfo info;
        if (skinFindPreset(old.presetId, &info)) {
            family = info.family;
        }
    }
    if (family.isEmpty()) {
        if (deletedId.startsWith(QLatin1String("xiaobai-t9-qinglang"))) {
            family = QStringLiteral("qinglang");
        } else if (deletedId.startsWith(QLatin1String("xiaobai-t9-contrast"))) {
            family = QStringLiteral("contrast");
        }
    }
    if (!family.isEmpty()) {
        const QString candidate =
            QStringLiteral("xiaobai-t9-%1-%2").arg(family, darkSlot ? QStringLiteral("dark") : QStringLiteral("light"));
        if (candidate != deletedId && themeInstalled(env, state, candidate)) {
            *target = candidate;
            return true;
        }
    }
    *target = darkSlot ? QStringLiteral("default-dark") : QStringLiteral("default");
    return false;
}

} // namespace

SkinOperationResult SkinStore::deleteTheme(const QString &themeId, bool force)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    if (!env.blockers.isEmpty()) {
        res.error = QStringLiteral("无法写入：") + env.blockers.join(QStringLiteral("；"));
        return res;
    }
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    if (!state.themes.contains(themeId)) {
        bool discovered = false;
        for (const DiscoveredTheme &d : discoverThemes(env, nullptr)) {
            if (d.id == themeId) {
                discovered = true;
                break;
            }
        }
        res.error = discovered
                        ? QStringLiteral("只能删除受管主题（外部/系统主题不可删除）：") + themeId
                        : QStringLiteral("主题不存在：") + themeId;
        return res;
    }
    const ClassicUi cui = readClassicUi(env);
    if (cui.exists && !cui.valid) {
        res.error = QStringLiteral("%1 解析失败，无法判断引用关系：%2").arg(env.configLabel, cui.error);
        return res;
    }
    const StoredTheme old = state.themes.value(themeId);
    const QString dir = env.themesRoot + QLatin1Char('/') + themeId;
    QString digestBefore;
    QString derr;
    if (!computeDirDigest(dir, &digestBefore, &derr)) {
        res.error = QStringLiteral("无法校验主题目录：") + derr;
        return res;
    }
    const bool dirExists = QFileInfo::exists(dir);
    if (digestBefore != old.digest && !force) {
        res.conflict = true;
        res.error = QStringLiteral("检测到外部修改，已中止且未写入任何内容：主题目录 %1 的内容与登记摘要不一致（可能被外部修改）")
                        .arg(themeId);
        return res;
    }

    QList<IniRequest> reqs;
    if (cui.valid) {
        if (cui.theme == themeId) {
            QString target;
            resolveRebindTarget(env, state, old, themeId, false, &target);
            reqs << IniRequest{env.themeKey, true, target};
        }
        if (env.supportsDark && cui.darkTheme == themeId) {
            QString target;
            resolveRebindTarget(env, state, old, themeId, true, &target);
            reqs << IniRequest{env.darkThemeKey, true, target};
        }
    }
    IniPlan ini;
    QString iniErr;
    const IniPrepareStatus st = prepareIniPlan(cui, reqs, state.lastWritten, force, &ini, &iniErr);
    if (st == IniPrepareStatus::Error) {
        res.error = iniErr;
        return res;
    }
    if (st == IniPrepareStatus::Conflict) {
        res.conflict = true;
        res.error = iniErr;
        return res;
    }
    const QString txId = makeTxId(env, state);
    PlanOp op;
    op.id = themeId;
    op.action = QStringLiteral("delete");
    op.digestBefore = digestBefore;
    op.digestAfter = QString();
    op.baselineAction =
        pathExists(env.baselinesRoot + QLatin1Char('/') + themeId) ? QStringLiteral("moved") : QStringLiteral("none");
    CommitPlan plan;
    plan.ops.append(op);
    plan.hasIniRequests = ini.hasRequests;
    plan.iniChanged = ini.changed;
    plan.oldIniContent = cui.bytes;
    plan.oldIniExisted = cui.exists;
    plan.newIniContent = ini.newContent;
    plan.newIniDigest = ini.digestAfter;
    plan.newLastWritten = ini.newLastWritten;
    plan.iniEdits = ini.edits;
    plan.reload = ini.changed;
    res = finalizeOperation(env, state, plan, QStringLiteral("delete"), themeId, QStringList{themeId}, txId,
                            reloadHandler_);
    if (res.ok && !dirExists) {
        res.warnings.append(QStringLiteral("主题目录已不存在，仅移除了受管登记与基线"));
    }
    return res;
}

// ----- 重置 -----

SkinOperationResult SkinStore::resetTheme(const QString &themeId, bool force)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    if (!env.blockers.isEmpty()) {
        res.error = QStringLiteral("无法写入：") + env.blockers.join(QStringLiteral("；"));
        return res;
    }
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    if (!state.themes.contains(themeId)) {
        res.error = QStringLiteral("只能重置受管主题：") + themeId;
        return res;
    }
    const ClassicUi cui = readClassicUi(env);
    const StoredTheme old = state.themes.value(themeId);
    const QString dir = env.themesRoot + QLatin1Char('/') + themeId;
    QString digestBefore;
    QString derr;
    if (!computeDirDigest(dir, &digestBefore, &derr)) {
        res.error = QStringLiteral("无法校验主题目录：") + derr;
        return res;
    }
    if (digestBefore != old.digest && !force) {
        res.conflict = true;
        res.error = QStringLiteral("检测到外部修改，已中止且未写入任何内容：主题目录 %1 的内容与登记摘要不一致（可能被外部修改）")
                        .arg(themeId);
        return res;
    }
    const QString baselineDir = env.baselinesRoot + QLatin1Char('/') + themeId;
    const QFileInfo bfi(baselineDir);
    if (bfi.isSymLink() || !bfi.exists() || !bfi.isDir()
        || !QFileInfo::exists(baselineDir + QStringLiteral("/theme.conf"))) {
        res.error = QStringLiteral("基线快照不存在或不可用，无法重置：") + themeId;
        return res;
    }
    const QString txId = makeTxId(env, state);
    const QString stagedDir = env.stagingRoot + QLatin1Char('/') + txId + QLatin1Char('/') + themeId;
    QString stagedDigest;
    QStringList warnings;
    SkinTheme stagedTheme;
    if (!stageRawTheme(baselineDir, stagedDir, env.framework, &old.baselineRecipes, &old.baselineModes,
                       &stagedTheme, &stagedDigest, &warnings, &err)) {
        removeTree(env.stagingRoot + QLatin1Char('/') + txId);
        res.error = QStringLiteral("基线快照不可用：") + err;
        return res;
    }
    PlanOp op;
    op.id = themeId;
    op.action = QStringLiteral("replace");
    op.stagedDir = stagedDir;
    op.digestBefore = digestBefore;
    op.digestAfter = stagedDigest;
    op.baselineAction = QStringLiteral("none");
    StoredTheme nm = old;
    nm.digest = stagedDigest;
    nm.updatedAt = nowIsoUtc();
    nm.modes = old.baselineModes;
    nm.recipes = old.baselineRecipes;
    if (nm.baselineDigest.isEmpty()) {
        nm.baselineDigest = stagedDigest;
    }
    op.newManaged = nm;
    op.hasNew = true;
    CommitPlan plan;
    plan.ops.append(op);
    plan.reload = cui.valid
                  && (cui.theme == themeId
                      || (env.supportsDark && cui.useDark && cui.darkTheme == themeId));
    res = finalizeOperation(env, state, plan, QStringLiteral("reset"), themeId, QStringList{themeId}, txId,
                            reloadHandler_);
    res.warnings.append(warnings);
    return res;
}

// ----- 保存草稿 -----

namespace {

void syncNativeRecipe(const SkinTheme &theme, SkinImageRole role, SkinRoleRecipe *recipe)
{
    if (role == SkinImageRole::PrevPage || role == SkinImageRole::NextPage) {
        recipe->fill = theme.value(QStringLiteral("InputPanel/NormalColor"));
        recipe->border = QStringLiteral("#00000000");
        recipe->borderWidth = 0;
    } else if (role == SkinImageRole::CheckBox) {
        recipe->fill = theme.value(QStringLiteral("Menu/CheckBox/Color"));
        recipe->border = QStringLiteral("#00000000");
        recipe->borderWidth = 0;
    } else if (role == SkinImageRole::SubMenu) {
        recipe->fill = theme.value(QStringLiteral("Menu/SubMenu/Color"));
        recipe->border = QStringLiteral("#00000000");
        recipe->borderWidth = 0;
    } else {
        const QString group = skinRoleGroupPath(role);
        recipe->fill = theme.value(group + QStringLiteral("/Color"));
        recipe->border = theme.value(group + QStringLiteral("/BorderColor"));
        recipe->borderWidth = theme.value(group + QStringLiteral("/BorderWidth")).toInt();
    }
}

bool draftToMaterialize(const StoreEnv &env, const StoreState &state, const QString &themeId, const SkinDraft &draft,
                        MaterializeInput *out, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    Q_UNUSED(state);
    *out = MaterializeInput();
    out->framework = env.framework;
    out->theme = draft.theme;
    out->existingDir = env.themesRoot + QLatin1Char('/') + themeId;
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        RoleSource &src = out->roles[static_cast<size_t>(i)];
        src.mode = draft.modes[static_cast<size_t>(i)];
        src.recipe = draft.recipes.roles[static_cast<size_t>(i)];
        if (src.mode == SkinImageMode::Native) {
            // 原生模式以 theme.conf 的颜色/边框键为准，同步到配方历史，保证状态与真值一致。
            syncNativeRecipe(draft.theme, role, &src.recipe);
        }
        QString rerr;
        if (!validateRecipe(src.recipe, &rerr)) {
            return fail(QStringLiteral("图片组 %1 配方非法：%2").arg(skinRoleId(role), rerr));
        }
        if (src.mode == SkinImageMode::Custom) {
            const SkinCustomImage &ci = draft.customImages[static_cast<size_t>(i)];
            QByteArray bytes;
            if (!ci.data.isEmpty()) {
                QString perr;
                if (!skinValidatePngBytes(ci.data, nullptr, &perr)) {
                    return fail(QStringLiteral("自定义图片组 %1 校验失败：%2").arg(skinRoleId(role), perr));
                }
                bytes = ci.data;
            } else if (!ci.sourcePath.isEmpty()) {
                if (!SkinStore::validatePngFile(ci.sourcePath, &rerr)) {
                    return fail(QStringLiteral("自定义图片组 %1 无效：%2").arg(skinRoleId(role), rerr));
                }
                QFile file(ci.sourcePath);
                if (!file.open(QIODevice::ReadOnly)) {
                    return fail(QStringLiteral("无法读取自定义图片 %1").arg(ci.sourcePath));
                }
                bytes = file.readAll();
                file.close();
                QString perr;
                if (!skinValidatePngBytes(bytes, nullptr, &perr)) {
                    return fail(QStringLiteral("自定义图片组 %1 校验失败：%2").arg(skinRoleId(role), perr));
                }
            } else {
                const QString fn = draft.theme.value(skinRoleImageKey(role));
                if (fn.isEmpty()) {
                    return fail(QStringLiteral("图片组 %1 为自定义模式，但未选择图片且没有可沿用的现有图片")
                                    .arg(skinRoleId(role)));
                }
                if (!readThemePng(out->existingDir, fn, &bytes, &rerr)) {
                    return fail(QStringLiteral("图片组 %1 沿用现有图片失败：%2").arg(skinRoleId(role), rerr));
                }
            }
            src.bytes = bytes;
            src.hasBytes = true;
        }
    }
    return true;
}

} // namespace

SkinOperationResult SkinStore::saveTheme(const QString &themeId, const SkinDraft &draft, bool apply, bool force)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    if (!env.blockers.isEmpty()) {
        res.error = QStringLiteral("无法写入：") + env.blockers.join(QStringLiteral("；"));
        return res;
    }
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    if (!skinIsValidThemeId(themeId)) {
        res.error = QStringLiteral("主题 ID 非法：") + themeId;
        return res;
    }
    if (!state.themes.contains(themeId)) {
        res.error = QStringLiteral("只能保存受管主题：") + themeId;
        return res;
    }
    const ClassicUi cui = readClassicUi(env);
    if (cui.exists && !cui.valid) {
        res.error = QStringLiteral("%1 解析失败，无法安全写入：%2").arg(env.configLabel, cui.error);
        return res;
    }
    QString verr;
    if (!validateDraft(draft, &verr)) {
        res.error = QStringLiteral("草稿校验失败：") + verr;
        return res;
    }
    const StoredTheme old = state.themes.value(themeId);
    const QString dir = env.themesRoot + QLatin1Char('/') + themeId;
    QString digestBefore;
    QString derr;
    if (!computeDirDigest(dir, &digestBefore, &derr)) {
        res.error = QStringLiteral("无法校验主题目录：") + derr;
        return res;
    }
    if (digestBefore != old.digest && !force) {
        res.conflict = true;
        res.error = QStringLiteral("检测到外部修改，已中止且未写入任何内容：主题目录 %1 的内容与登记摘要不一致（可能被外部修改）")
                        .arg(themeId);
        return res;
    }
    const QString txId = makeTxId(env, state);
    const QString stagingTx = env.stagingRoot + QLatin1Char('/') + txId;
    auto cleanupStaging = [&stagingTx]() { removeTree(stagingTx); };

    MaterializeInput mi;
    if (!draftToMaterialize(env, state, themeId, draft, &mi, &err)) {
        cleanupStaging();
        res.error = err;
        return res;
    }
    const QString stagedDir = stagingTx + QLatin1Char('/') + themeId;
    QString stagedDigest;
    QStringList warnings;
    if (!materializeTheme(mi, stagedDir, &stagedDigest, &err, &warnings)) {
        cleanupStaging();
        res.error = err;
        return res;
    }
    PlanOp op;
    op.id = themeId;
    op.action = QStringLiteral("replace");
    op.stagedDir = stagedDir;
    op.digestBefore = digestBefore;
    op.digestAfter = stagedDigest;
    op.baselineAction = QStringLiteral("none");
    StoredTheme nm = old;
    if (old.origin == QLatin1String("preset")) {
        nm.origin = QStringLiteral("custom");
    }
    nm.digest = stagedDigest;
    nm.updatedAt = nowIsoUtc();
    nm.modes = draft.modes;
    {
        // 保存与 theme.conf 真值同步后的配方（原生模式以颜色/边框键为准）。
        SkinRecipeSet savedRecipes = draft.recipes;
        for (int i = 0; i < kSkinImageRoleCount; ++i) {
            savedRecipes.roles[static_cast<size_t>(i)] = mi.roles[static_cast<size_t>(i)].recipe;
        }
        nm.recipes = savedRecipes;
    }
    op.newManaged = nm;
    op.hasNew = true;

    QList<IniRequest> reqs;
    if (apply) {
        reqs << IniRequest{env.themeKey, true, themeId};
        if (env.supportsDark) {
            reqs << IniRequest{env.useDarkThemeKey, true, QStringLiteral("False")};
        }
    }
    IniPlan ini;
    QString iniErr;
    const IniPrepareStatus st = prepareIniPlan(cui, reqs, state.lastWritten, force, &ini, &iniErr);
    if (st == IniPrepareStatus::Error) {
        cleanupStaging();
        res.error = iniErr;
        return res;
    }
    if (st == IniPrepareStatus::Conflict) {
        cleanupStaging();
        res.conflict = true;
        res.error = iniErr;
        return res;
    }
    const bool active =
        cui.valid && (cui.theme == themeId || (env.supportsDark && cui.useDark && cui.darkTheme == themeId));
    CommitPlan plan;
    plan.ops.append(op);
    plan.hasIniRequests = ini.hasRequests;
    plan.iniChanged = ini.changed;
    plan.oldIniContent = cui.bytes;
    plan.oldIniExisted = cui.exists;
    plan.newIniContent = ini.newContent;
    plan.newIniDigest = ini.digestAfter;
    plan.newLastWritten = ini.newLastWritten;
    plan.iniEdits = ini.edits;
    plan.reload = ini.changed || active;
    res = finalizeOperation(env, state, plan, QStringLiteral("save"), themeId, QStringList{themeId}, txId,
                            reloadHandler_);
    res.warnings.append(warnings);
    return res;
}

// ----- 导入 -----

SkinOperationResult SkinStore::importTheme(const QString &sourceDir, const QString &displayName, bool apply,
                                           bool force)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    if (!env.blockers.isEmpty()) {
        res.error = QStringLiteral("无法写入：") + env.blockers.join(QStringLiteral("；"));
        return res;
    }
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    const ClassicUi cui = readClassicUi(env);
    if (cui.exists && !cui.valid) {
        res.error = QStringLiteral("%1 解析失败，无法安全写入：%2").arg(env.configLabel, cui.error);
        return res;
    }
    if (sourceDir.trimmed().isEmpty() || !QDir::isAbsolutePath(sourceDir)) {
        res.error = QStringLiteral("导入源必须是绝对路径");
        return res;
    }
    const QString src = QDir::cleanPath(sourceDir);
    const QFileInfo sfi(src);
    if (sfi.isSymLink()) {
        res.error = QStringLiteral("导入源不能是符号链接");
        return res;
    }
    if (!sfi.exists() || !sfi.isDir()) {
        res.error = QStringLiteral("导入源不是目录：") + src;
        return res;
    }
    const QFileInfoList entries =
        QDir(src).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : entries) {
        if (fi.isSymLink()) {
            res.error = QStringLiteral("导入源包含符号链接：") + fi.fileName();
            return res;
        }
        if (fi.isDir()) {
            res.error = QStringLiteral("导入源包含子目录：") + fi.fileName();
            return res;
        }
        if (!fi.isFile()) {
            res.error = QStringLiteral("导入源包含非常规文件：") + fi.fileName();
            return res;
        }
    }
    const bool isPackage = QFileInfo::exists(src + QStringLiteral("/skin.json"));
    res.importedDirectly = !isPackage;

    const QString txId = makeTxId(env, state);
    const QString stagingTx = env.stagingRoot + QLatin1Char('/') + txId;
    auto cleanupStaging = [&stagingTx]() { removeTree(stagingTx); };

    QString sourceName;
    QStringList warnings;
    if (isPackage) {
        QByteArray skinJson;
        QString rerr;
        if (!readFileLimited(src + QStringLiteral("/skin.json"), kMaxSkinJsonBytes, &skinJson, &rerr)) {
            res.error = QStringLiteral("读取 skin.json 失败：") + rerr;
            return res;
        }
        QJsonParseError jerr;
        const QJsonDocument doc = QJsonDocument::fromJson(skinJson, &jerr);
        if (jerr.error != QJsonParseError::NoError || !doc.isObject()) {
            res.error = QStringLiteral("skin.json 不是有效 JSON：") + jerr.errorString();
            return res;
        }
        const QJsonObject root = doc.object();
        if (root.value(QStringLiteral("format")).toString() != QLatin1String("xiaobai-t9-skin")) {
            res.error = QStringLiteral("skin.json 的 format 必须为 xiaobai-t9-skin");
            return res;
        }
        if (!root.value(QStringLiteral("version")).isDouble() || root.value(QStringLiteral("version")).toInt(-1) != 1) {
            res.error = QStringLiteral("仅支持 skin.json version 1");
            return res;
        }
        if (!root.value(QStringLiteral("schemaVersion")).isDouble()
            || root.value(QStringLiteral("schemaVersion")).toInt(-1) != 1) {
            res.error = QStringLiteral("不支持的 skin.json schemaVersion（仅支持 1）");
            return res;
        }
        sourceName = root.value(QStringLiteral("sourceThemeId")).toString();
        if (!root.value(QStringLiteral("assets")).isArray()) {
            res.error = QStringLiteral("skin.json 缺少 assets 清单");
            return res;
        }
        const QJsonArray assets = root.value(QStringLiteral("assets")).toArray();
        if (assets.isEmpty() || assets.size() > kMaxPackagePngCount + 2) {
            res.error = QStringLiteral("skin.json 的 assets 数量非法");
            return res;
        }
        QSet<QString> listed;
        QSet<QString> pngListed;
        QByteArray themeConfBytes;
        bool hasThemeConf = false;
        qint64 totalBytes = 0;
        for (const QJsonValue &v : assets) {
            if (!v.isObject()) {
                res.error = QStringLiteral("skin.json 的 assets 项格式非法");
                return res;
            }
            const QJsonObject a = v.toObject();
            const QString file = a.value(QStringLiteral("file")).toString();
            const QString sha = a.value(QStringLiteral("sha256")).toString().toLower();
            if (!a.value(QStringLiteral("size")).isDouble() || a.value(QStringLiteral("size")).toDouble(-1) < 0) {
                res.error = QStringLiteral("清单项 %1 缺少合法的 size").arg(file);
                return res;
            }
            const qint64 size = qint64(a.value(QStringLiteral("size")).toDouble(-1));
            if (file != QLatin1String("theme.conf") && !isSafePngFileName(file)) {
                res.error = QStringLiteral("清单包含非法文件名：") + file;
                return res;
            }
            if (file == QLatin1String("skin.json")) {
                res.error = QStringLiteral("清单不得包含 skin.json");
                return res;
            }
            if (listed.contains(file)) {
                res.error = QStringLiteral("清单包含重复文件：") + file;
                return res;
            }
            if (sha.size() != 64 || sha.contains(QRegularExpression(QStringLiteral("[^0-9a-f]")))) {
                res.error = QStringLiteral("清单项 %1 的 sha256 非法").arg(file);
                return res;
            }
            listed.insert(file);
            if (!QFileInfo::exists(src + QLatin1Char('/') + file)) {
                res.error = QStringLiteral("清单列出的文件不存在：") + file;
                return res;
            }
            QByteArray data;
            if (!readFileLimited(src + QLatin1Char('/') + file,
                                 file == QLatin1String("theme.conf") ? 65536 : kSkinMaxPngBytes, &data, &rerr)) {
                res.error = QStringLiteral("读取清单文件 %1 失败：%2").arg(file, rerr);
                return res;
            }
            if (data.size() != size) {
                res.error = QStringLiteral("文件 %1 的大小与清单不一致").arg(file);
                return res;
            }
            if (sha256Hex(data) != sha) {
                res.error = QStringLiteral("文件 %1 的 SHA-256 与清单不一致").arg(file);
                return res;
            }
            totalBytes += data.size();
            if (file == QLatin1String("theme.conf")) {
                if (data.size() > 65536) {
                    res.error = QStringLiteral("theme.conf 超过 64 KiB 上限");
                    return res;
                }
                hasThemeConf = true;
                themeConfBytes = data;
            } else {
                if (!skinValidatePngBytes(data, nullptr, &rerr)) {
                    res.error = QStringLiteral("图片 %1 校验失败：%2").arg(file, rerr);
                    return res;
                }
                pngListed.insert(file);
            }
        }
        if (!hasThemeConf) {
            res.error = QStringLiteral("清单缺少 theme.conf");
            return res;
        }
        if (totalBytes > kMaxPackageTotalBytes) {
            res.error = QStringLiteral("导入包总大小超过 5 MiB");
            return res;
        }
        if (pngListed.size() > kMaxPackagePngCount) {
            res.error = QStringLiteral("导入包图片数量超过 64");
            return res;
        }
        for (const QFileInfo &fi : entries) {
            const QString name = fi.fileName();
            if (name == QLatin1String("skin.json")) {
                continue;
            }
            if (!listed.contains(name)) {
                res.error = QStringLiteral("包内包含未列入清单的文件：") + name;
                return res;
            }
        }
        // 扫描包内 generator（可选）；先解析主题以校验引用图片。
        SkinTheme parsedTheme;
        QString perr;
        QStringList unknown;
        QStringList w2;
        if (!SkinTheme::parse(themeConfBytes, &parsedTheme, &perr, &unknown, &w2, false)) {
            res.error = QStringLiteral("theme.conf 解析失败：") + perr;
            return res;
        }
        if (!unknown.isEmpty()) {
            warnings.append(QStringLiteral("已忽略未知键：") + unknown.join(QStringLiteral(", ")));
        }
        warnings.append(w2);
        QString nerr;
        if (!parsedTheme.normalize(&nerr)) {
            res.error = QStringLiteral("主题校验失败：") + nerr;
            return res;
        }
        for (const QString &fn : referencedImages(parsedTheme)) {
            if (!pngListed.contains(fn)) {
                res.error = QStringLiteral("主题引用了包内不存在的图片：") + fn;
                return res;
            }
        }
        for (const QString &file : pngListed) {
            if (!referencedImages(parsedTheme).contains(file)) {
                warnings.append(QStringLiteral("包内未被主题引用的图片已忽略：") + file);
            }
        }
    }

    // 解析/校验主题（旧式目录由 stageRawTheme 完成；包模式已解析，仍统一走 stageRawTheme 净化）。
    SkinTheme parsedTheme;
    QStringList stageWarnings;
    if (!isPackage) {
        // 先探测主题配置是否可读，使错误信息更准确（实际解析在 stageRawTheme 中）。
        const bool hasCanonical = QFileInfo::exists(src + QStringLiteral("/theme.conf"))
                                  || QFileInfo(src + QStringLiteral("/theme.conf")).isSymLink();
        const bool hasFcitx4 = QFileInfo::exists(src + QStringLiteral("/fcitx_skin.conf"))
                               || QFileInfo(src + QStringLiteral("/fcitx_skin.conf")).isSymLink();
        if (env.framework != FcitxFramework::Fcitx4 && !hasCanonical) {
            res.error = QStringLiteral("旧式主题目录缺少 theme.conf：") + src;
            return res;
        }
        if (env.framework == FcitxFramework::Fcitx4 && !hasCanonical && !hasFcitx4) {
            res.error = QStringLiteral("旧式主题目录缺少 theme.conf 或 fcitx_skin.conf：") + src;
            return res;
        }
        const QSet<QString> allNames = [&entries]() {
            QSet<QString> s;
            for (const QFileInfo &fi : entries) {
                s.insert(fi.fileName());
            }
            return s;
        }();
        SkinTheme tmpTheme;
        QStringList preWarnings;
        QString perr;
        if (!loadThemeConfigFromDir(src, QFileInfo(src).fileName(), env.framework, false, &tmpTheme, &preWarnings,
                                    &perr)) {
            res.error = perr;
            return res;
        }
        warnings.append(preWarnings);
        QString nerr;
        if (!tmpTheme.normalize(&nerr)) {
            res.error = QStringLiteral("主题校验失败：") + nerr;
            return res;
        }
        const QStringList refs = referencedImages(tmpTheme);
        for (const QFileInfo &fi : entries) {
            const QString name = fi.fileName();
            if (name == QLatin1String("theme.conf") || name == QLatin1String("fcitx_skin.conf")) {
                continue;
            }
            if (refs.contains(name)) {
                continue;
            }
            if (allNames.contains(name)) {
                warnings.append(QStringLiteral("旧式主题目录中未引用的文件已忽略：") + name);
            }
        }
    }

    // 暂存（净化后的 theme.conf + 引用 PNG）
    const QString tempStage = stagingTx + QStringLiteral("/import");
    QString stagedDigest;
    if (!stageRawTheme(src, tempStage, env.framework, nullptr, nullptr, &parsedTheme, &stagedDigest, &stageWarnings, &err)) {
        cleanupStaging();
        res.error = QStringLiteral("导入失败：") + err;
        return res;
    }
    warnings.append(stageWarnings);

    // 名称与模式/配方
    QString enBase = parsedTheme.value(QStringLiteral("Metadata/Name")).trimmed();
    if (enBase.isEmpty()) {
        enBase = QFileInfo(src).fileName();
    }
    QString zhBase = parsedTheme.value(QStringLiteral("Metadata/Name[zh_CN]")).trimmed();
    if (zhBase.isEmpty()) {
        zhBase = enBase;
    }
    const QString requestedName = displayName.trimmed();
    if (!requestedName.isEmpty()) {
        parsedTheme.setValue(QStringLiteral("Metadata/Name"), requestedName);
        parsedTheme.setValue(QStringLiteral("Metadata/Name[zh_CN]"), requestedName);
    }
    std::array<SkinImageMode, kSkinImageRoleCount> modes = skinInferModes(parsedTheme);
    SkinRecipeSet recipes = skinInferRecipes(parsedTheme);
    if (isPackage) {
        QByteArray skinJson;
        QString rerr;
        readFileLimited(src + QStringLiteral("/skin.json"), kMaxSkinJsonBytes, &skinJson, &rerr);
        const QJsonDocument doc = QJsonDocument::fromJson(skinJson);
        const QJsonObject root = doc.object();
        if (root.contains(QStringLiteral("generator"))) {
            if (!root.value(QStringLiteral("generator")).isObject()) {
                cleanupStaging();
                res.error = QStringLiteral("skin.json 的 generator 格式非法");
                return res;
            }
            const QJsonObject gen = root.value(QStringLiteral("generator")).toObject();
            if (!gen.value(QStringLiteral("version")).isDouble() || gen.value(QStringLiteral("version")).toInt(-1) != 1) {
                cleanupStaging();
                res.error = QStringLiteral("skin.json 的 generator.version 仅支持 1");
                return res;
            }
            if (!gen.value(QStringLiteral("roles")).isObject()) {
                cleanupStaging();
                res.error = QStringLiteral("skin.json 的 generator.roles 格式非法");
                return res;
            }
            const QJsonObject rolesObj = gen.value(QStringLiteral("roles")).toObject();
            for (int i = 0; i < kSkinImageRoleCount; ++i) {
                const SkinImageRole role = static_cast<SkinImageRole>(i);
                const QString rid = skinRoleId(role);
                if (!rolesObj.contains(rid)) {
                    continue;
                }
                if (!rolesObj.value(rid).isObject()) {
                    cleanupStaging();
                    res.error = QStringLiteral("generator.roles.%1 格式非法").arg(rid);
                    return res;
                }
                const QJsonObject ro = rolesObj.value(rid).toObject();
                SkinImageMode mode = SkinImageMode::Native;
                if (!skinImageModeFromId(ro.value(QStringLiteral("mode")).toString(), &mode)) {
                    cleanupStaging();
                    res.error = QStringLiteral("generator.roles.%1.mode 非法").arg(rid);
                    return res;
                }
                SkinRoleRecipe recipe;
                QString rgerr;
                if (!recipeFromJson(ro, &recipe, &rgerr)) {
                    cleanupStaging();
                    res.error = QStringLiteral("generator.roles.%1 配方非法：%2").arg(rid, rgerr);
                    return res;
                }
                modes[static_cast<size_t>(i)] = mode;
                recipes.roles[static_cast<size_t>(i)] = recipe;
            }
        }
    }
    // 模式与 Image 一致性（导入后的最终主题，名称修改不影响 Image）
    {
        SkinTheme check = parsedTheme;
        for (int i = 0; i < kSkinImageRoleCount; ++i) {
            const SkinImageRole role = static_cast<SkinImageRole>(i);
            const SkinImageMode mode = modes[static_cast<size_t>(i)];
            const QString image = check.value(skinRoleImageKey(role));
            if (mode == SkinImageMode::Native && !image.isEmpty()) {
                cleanupStaging();
                res.error = QStringLiteral("图片组 %1 标为原生模式，但 theme.conf 仍指定了 Image").arg(skinRoleId(role));
                return res;
            }
            if (mode == SkinImageMode::Generated && image != skinRoleFileName(role)) {
                cleanupStaging();
                res.error = QStringLiteral("图片组 %1 标为生成模式，但 Image 不是预期文件名").arg(skinRoleId(role));
                return res;
            }
            if (mode == SkinImageMode::Custom && image.isEmpty()) {
                cleanupStaging();
                res.error = QStringLiteral("图片组 %1 标为自定义模式，但缺少 Image").arg(skinRoleId(role));
                return res;
            }
        }
    }

    // 重写暂存 theme.conf（名称覆盖后）并计算摘要
    const QString stagedDir = stagingTx + QLatin1Char('/') + QStringLiteral("final");
    {
        QString nerr2;
        if (!parsedTheme.normalize(&nerr2)) {
            cleanupStaging();
            res.error = QStringLiteral("主题校验失败：") + nerr2;
            return res;
        }
        if (!mkdirp(stagedDir)) {
            cleanupStaging();
            res.error = QStringLiteral("无法创建暂存目录");
            return res;
        }
        const QFileInfoList stagedFiles = QDir(tempStage).entryInfoList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
        for (const QFileInfo &fi : stagedFiles) {
            if (fi.fileName() == QLatin1String("theme.conf")) {
                continue;
            }
            if (!QFile::copy(fi.absoluteFilePath(), stagedDir + QLatin1Char('/') + fi.fileName())) {
                cleanupStaging();
                res.error = QStringLiteral("复制主题资源失败：") + fi.fileName();
                return res;
            }
            QFile::setPermissions(stagedDir + QLatin1Char('/') + fi.fileName(), perms0644());
        }
        if (!writeFileAtomic(stagedDir + QStringLiteral("/theme.conf"), parsedTheme.serialize(), perms0644(), &err)) {
            cleanupStaging();
            res.error = err;
            return res;
        }
        if (env.framework == FcitxFramework::Fcitx4) {
            if (!writeFcitx4Companion(parsedTheme, recipes, modes, stagedDir, &err)) {
                cleanupStaging();
                res.error = err;
                return res;
            }
        }
        if (!computeDirDigest(stagedDir, &stagedDigest, &err)) {
            cleanupStaging();
            res.error = err;
            return res;
        }
    }

    const QString baseSourceId = !sourceName.trimmed().isEmpty() ? sourceName : QFileInfo(src).fileName();
    const QString base = sanitizeThemeIdBase(baseSourceId.isEmpty() ? QStringLiteral("imported") : baseSourceId);
    const QString newId = allocateThemeId(env, state, base, false);
    if (newId.isEmpty()) {
        cleanupStaging();
        res.error = QStringLiteral("无法分配新的主题 ID");
        return res;
    }
    if (newId != base) {
        warnings.append(QStringLiteral("主题 ID \"%1\" 不可用，已使用 \"%2\"").arg(base, newId));
    }
    QString family;
    QString presetId;
    bool dark = false;
    inferFamilyDark(newId, &family, &presetId, &dark);

    PlanOp op;
    op.id = newId;
    op.action = QStringLiteral("create");
    op.stagedDir = stagedDir;
    op.digestBefore = QString();
    op.digestAfter = stagedDigest;
    op.baselineAction = QStringLiteral("created");
    StoredTheme nm;
    nm.origin = QStringLiteral("imported");
    nm.presetId = QString();
    nm.family = family;
    nm.dark = dark;
    nm.digest = stagedDigest;
    nm.updatedAt = nowIsoUtc();
    nm.modes = modes;
    nm.recipes = recipes;
    nm.baselineDigest = stagedDigest;
    nm.baselineModes = modes;
    nm.baselineRecipes = recipes;
    op.newManaged = nm;
    op.hasNew = true;

    QList<IniRequest> reqs;
    if (apply) {
        reqs << IniRequest{env.themeKey, true, newId};
        if (env.supportsDark) {
            reqs << IniRequest{env.useDarkThemeKey, true, QStringLiteral("False")};
        }
    }
    IniPlan ini;
    QString iniErr;
    const IniPrepareStatus st = prepareIniPlan(cui, reqs, state.lastWritten, force, &ini, &iniErr);
    if (st == IniPrepareStatus::Error) {
        cleanupStaging();
        res.error = iniErr;
        return res;
    }
    if (st == IniPrepareStatus::Conflict) {
        cleanupStaging();
        res.conflict = true;
        res.error = iniErr;
        return res;
    }
    CommitPlan plan;
    plan.ops.append(op);
    plan.hasIniRequests = ini.hasRequests;
    plan.iniChanged = ini.changed;
    plan.oldIniContent = cui.bytes;
    plan.oldIniExisted = cui.exists;
    plan.newIniContent = ini.newContent;
    plan.newIniDigest = ini.digestAfter;
    plan.newLastWritten = ini.newLastWritten;
    plan.iniEdits = ini.edits;
    plan.reload = ini.changed;
    res = finalizeOperation(env, state, plan, QStringLiteral("import"), newId, QStringList{newId}, txId,
                            reloadHandler_);
    res.warnings.append(warnings);
    if (res.ok) {
        res.themeId = newId;
        res.themeIds = QStringList{newId};
        res.importedDirectly = !isPackage;
    }
    return res;
}

// ----- 导出 -----

SkinOperationResult SkinStore::exportTheme(const QString &themeId, const QString &destinationDir)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    if (destinationDir.trimmed().isEmpty() || !QDir::isAbsolutePath(destinationDir)) {
        res.error = QStringLiteral("导出目标必须是绝对路径");
        return res;
    }
    const QFileInfo destInfo(destinationDir);
    if (!destInfo.exists() || !destInfo.isDir()) {
        res.error = QStringLiteral("导出目标目录必须已存在：") + destinationDir;
        return res;
    }
    const QString dest = destInfo.canonicalFilePath();
    if (dest.isEmpty()) {
        res.error = QStringLiteral("无法解析导出目标目录");
        return res;
    }
    auto within = [](const QString &base, const QString &path) {
        if (base.isEmpty()) {
            return false;
        }
        const QString b = QDir::cleanPath(base);
        const QString p = QDir::cleanPath(path);
        return p == b || p.startsWith(b + QLatin1Char('/'));
    };
    auto canonicalOrClean = [](const QString &path) {
        const QFileInfo fi(path);
        if (fi.exists()) {
            const QString c = fi.canonicalFilePath();
            if (!c.isEmpty()) {
                return c;
            }
        }
        return QDir::cleanPath(path);
    };
    if (within(canonicalOrClean(env.fcitxConfigRoot), dest) || within(canonicalOrClean(env.fcitxDataRoot), dest)
        || within(env.configHome + QStringLiteral("/fcitx5"), dest)
        || within(env.themesRoot, dest)) {
        res.error = QStringLiteral("导出目标不能位于 fcitx 配置目录或主题目录内");
        return res;
    }
    const ResolvedTheme rt = resolveTheme(env, state, themeId);
    if (!rt.found) {
        res.error = QStringLiteral("主题不存在：") + themeId;
        return res;
    }
    if (!rt.error.isEmpty()) {
        res.error = QStringLiteral("主题不可用：") + rt.error;
        return res;
    }
    SkinTheme theme = rt.theme;
    QString nerr;
    if (!theme.normalize(&nerr)) {
        res.error = QStringLiteral("主题校验失败：") + nerr;
        return res;
    }
    QMap<QString, QByteArray> pngs;
    const QStringList refs = referencedImages(theme);
    if (rt.isPreset) {
        for (int i = 0; i < kSkinImageRoleCount; ++i) {
            const SkinImageRole role = static_cast<SkinImageRole>(i);
            if (rt.modes[static_cast<size_t>(i)] != SkinImageMode::Generated) {
                continue;
            }
            QImage image = skinGenerateRoleImage(role, rt.recipes.roles[static_cast<size_t>(i)], &err);
            if (image.isNull()) {
                res.error = QStringLiteral("生成预设图片失败：") + err;
                return res;
            }
            QString encErr;
            const QByteArray bytes = skinEncodePng(image, &encErr);
            if (bytes.isEmpty()) {
                res.error = QStringLiteral("编码预设图片失败：") + encErr;
                return res;
            }
            pngs.insert(skinRoleFileName(role), bytes);
        }
    } else {
        for (const QString &fn : refs) {
            QByteArray bytes;
            if (!readThemePng(rt.dir, fn, &bytes, &err)) {
                res.error = err;
                return res;
            }
            pngs.insert(fn, bytes);
        }
    }
    for (const QString &fn : refs) {
        if (!pngs.contains(fn)) {
            res.error = QStringLiteral("主题引用的图片 %1 不在导出内容中").arg(fn);
            return res;
        }
    }
    const QString pkgDir = dest + QLatin1Char('/') + rt.id + QStringLiteral(".t9skin");
    if (pathExists(pkgDir)) {
        res.error = QStringLiteral("导出包目录已存在：") + pkgDir;
        return res;
    }
    auto cleanupPkg = [&pkgDir]() { removeTree(pkgDir); };
    if (!QDir().mkpath(pkgDir)) {
        res.error = QStringLiteral("无法创建导出包目录：") + pkgDir;
        return res;
    }
    auto writeAsset = [&pkgDir, &cleanupPkg](const QString &name, const QByteArray &bytes, QString *outErr) {
        if (!writeFileAtomic(pkgDir + QLatin1Char('/') + name, bytes, perms0644(), outErr)) {
            cleanupPkg();
            return false;
        }
        return true;
    };
    for (auto it = pngs.constBegin(); it != pngs.constEnd(); ++it) {
        if (!writeAsset(it.key(), it.value(), &err)) {
            res.error = QStringLiteral("写入导出图片失败：") + err;
            return res;
        }
    }
    const QByteArray themeConf = theme.serialize();
    if (!writeAsset(QStringLiteral("theme.conf"), themeConf, &err)) {
        res.error = QStringLiteral("写入 theme.conf 失败：") + err;
        return res;
    }
    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("xiaobai-t9-skin"));
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("sourceThemeId"), rt.id);
    root.insert(QStringLiteral("createdAt"), nowIsoUtc());
    QJsonObject name;
    name.insert(QStringLiteral("default"), theme.value(QStringLiteral("Metadata/Name")));
    const QString zhName = theme.value(QStringLiteral("Metadata/Name[zh_CN]"));
    if (!zhName.isEmpty()) {
        name.insert(QStringLiteral("zh_CN"), zhName);
    }
    root.insert(QStringLiteral("name"), name);
    QJsonObject desc;
    const QString enDesc = theme.value(QStringLiteral("Metadata/Description"));
    const QString zhDesc = theme.value(QStringLiteral("Metadata/Description[zh_CN]"));
    if (!enDesc.isEmpty()) {
        desc.insert(QStringLiteral("default"), enDesc);
    }
    if (!zhDesc.isEmpty()) {
        desc.insert(QStringLiteral("zh_CN"), zhDesc);
    }
    root.insert(QStringLiteral("description"), desc);
    QJsonArray assets;
    {
        QJsonObject a;
        a.insert(QStringLiteral("file"), QStringLiteral("theme.conf"));
        a.insert(QStringLiteral("sha256"), sha256Hex(themeConf));
        a.insert(QStringLiteral("size"), themeConf.size());
        assets.append(a);
    }
    for (auto it = pngs.constBegin(); it != pngs.constEnd(); ++it) {
        QJsonObject a;
        a.insert(QStringLiteral("file"), it.key());
        a.insert(QStringLiteral("sha256"), sha256Hex(it.value()));
        a.insert(QStringLiteral("size"), it.value().size());
        assets.append(a);
    }
    root.insert(QStringLiteral("assets"), assets);
    QJsonObject generator;
    generator.insert(QStringLiteral("version"), 1);
    QJsonObject rolesObj;
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        QJsonObject ro = recipeToJson(rt.recipes.roles[static_cast<size_t>(i)]);
        ro.insert(QStringLiteral("mode"), skinImageModeId(rt.modes[static_cast<size_t>(i)]));
        rolesObj.insert(skinRoleId(role), ro);
    }
    generator.insert(QStringLiteral("roles"), rolesObj);
    root.insert(QStringLiteral("generator"), generator);
    const QByteArray skinJson = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (!writeAsset(QStringLiteral("skin.json"), skinJson, &err)) {
        res.error = QStringLiteral("写入 skin.json 失败：") + err;
        return res;
    }
    res.ok = true;
    res.packagePath = pkgDir;
    res.themeId = rt.id;
    res.themeIds = QStringList{rt.id};
    res.changedPaths = QStringList{pkgDir};
    return res;
}

// ----- 回滚 -----

SkinOperationResult SkinStore::rollbackTransaction(const QString &transactionId, bool force)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    if (!env.blockers.isEmpty()) {
        res.error = QStringLiteral("无法写入：") + env.blockers.join(QStringLiteral("；"));
        return res;
    }
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    QStringList changedPaths;
    QStringList warnings;
    bool conflict = false;
    SkinReloadResult reload;
    if (!performSingleRollback(env, &state, transactionId, force, reloadHandler_, &reload, &warnings, &changedPaths,
                               &err, &conflict)) {
        if (conflict) {
            res.conflict = true;
        }
        res.error = err;
        return res;
    }
    res.ok = true;
    res.transactionId = transactionId;
    res.changedPaths = changedPaths;
    res.warnings = warnings;
    res.reload = reload;
    for (const TxLog &tx : state.transactions) {
        if (tx.id == transactionId) {
            for (const ThemeOpLog &op : tx.themeOps) {
                res.themeIds.append(op.id);
            }
            res.themeId = tx.themeId;
            break;
        }
    }
    return res;
}

SkinOperationResult SkinStore::rollbackAll(bool force)
{
    SkinOperationResult res;
    StoreEnv env = buildEnv(paths_, framework_);
    if (!env.blockers.isEmpty()) {
        res.error = QStringLiteral("无法写入：") + env.blockers.join(QStringLiteral("；"));
        return res;
    }
    StoreState state;
    QString err;
    if (!loadState(env, &state, &err)) {
        res.error = QStringLiteral("状态文件损坏：") + err;
        return res;
    }
    QStringList order;
    for (int i = state.transactions.size() - 1; i >= 0; --i) {
        if (!state.transactions.at(i).rolledBack) {
            order.append(state.transactions.at(i).id);
        }
    }
    if (order.isEmpty()) {
        res.ok = true;
        res.warnings.append(QStringLiteral("没有可回滚的事务"));
        return res;
    }
    int rolled = 0;
    for (const QString &txId : order) {
        QStringList changedPaths;
        QStringList warnings;
        bool conflict = false;
        SkinReloadResult reload;
        QString rollErr;
        if (!performSingleRollback(env, &state, txId, force, reloadHandler_, &reload, &warnings, &changedPaths,
                                   &rollErr, &conflict)) {
            res.ok = false;
            res.conflict = conflict;
            res.error = rolled > 0
                            ? QStringLiteral("已回滚 %1 个事务后中止（%2）：%3").arg(rolled).arg(txId, rollErr)
                            : rollErr;
            res.transactionId = rolled > 0 ? order.at(rolled - 1) : QString();
            res.warnings = warnings;
            return res;
        }
        rolled++;
        res.transactionId = txId;
        res.changedPaths.append(changedPaths);
        res.warnings.append(warnings);
        res.reload = reload;
        for (const TxLog &tx : state.transactions) {
            if (tx.id == txId) {
                for (const ThemeOpLog &op : tx.themeOps) {
                    if (!res.themeIds.contains(op.id)) {
                        res.themeIds.append(op.id);
                    }
                }
                break;
            }
        }
    }
    res.ok = true;
    return res;
}

// ----- 校验 -----

bool SkinStore::validateDraft(const SkinDraft &draft, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    SkinTheme eff = draft.theme;
    for (int i = 0; i < kSkinImageRoleCount; ++i) {
        const SkinImageRole role = static_cast<SkinImageRole>(i);
        const SkinImageMode mode = draft.modes[static_cast<size_t>(i)];
        SkinRoleRecipe recipe = draft.recipes.roles[static_cast<size_t>(i)];
        const QString rid = skinRoleId(role);
        QString rerr;
        if (mode == SkinImageMode::Native) {
            syncNativeRecipe(eff, role, &recipe);
        }
        if (!validateRecipe(recipe, &rerr)) {
            return fail(QStringLiteral("图片组 %1 配方非法：%2").arg(rid, rerr));
        }
        switch (mode) {
        case SkinImageMode::Native:
            applyRoleVisuals(eff, role, recipe, SkinImageMode::Native, QString());
            break;
        case SkinImageMode::Generated: {
            QImage image = skinGenerateRoleImage(role, recipe, &rerr);
            if (image.isNull()) {
                return fail(QStringLiteral("图片组 %1 无法生成：%2").arg(rid, rerr));
            }
            QString encErr;
            const QByteArray bytes = skinEncodePng(image, &encErr);
            if (bytes.isEmpty() || !skinValidatePngBytes(bytes, nullptr, &encErr)) {
                return fail(QStringLiteral("图片组 %1 生成的 PNG 非法：%2").arg(rid, encErr));
            }
            applyRoleVisuals(eff, role, recipe, SkinImageMode::Generated, skinRoleFileName(role));
            break;
        }
        case SkinImageMode::Custom: {
            const SkinCustomImage &ci = draft.customImages[static_cast<size_t>(i)];
            QString imageName = eff.value(skinRoleImageKey(role));
            if (!ci.data.isEmpty()) {
                if (!skinValidatePngBytes(ci.data, nullptr, &rerr)) {
                    return fail(QStringLiteral("图片组 %1 的自定义 PNG 非法：%2").arg(rid, rerr));
                }
                imageName = QStringLiteral("custom-%1-000000000000.png").arg(rid);
            } else if (!ci.sourcePath.isEmpty()) {
                if (!SkinStore::validatePngFile(ci.sourcePath, &rerr)) {
                    return fail(QStringLiteral("图片组 %1 的自定义图片文件无效：%2").arg(rid, rerr));
                }
                imageName = QStringLiteral("custom-%1-000000000000.png").arg(rid);
            } else {
                if (imageName.trimmed().isEmpty()) {
                    return fail(QStringLiteral("图片组 %1 为自定义模式，但尚未选择图片").arg(rid));
                }
                if (!isSafePngFileName(imageName)) {
                    return fail(QStringLiteral("图片组 %1 的图片文件名非法：%2").arg(rid, imageName));
                }
            }
            applyRoleVisuals(eff, role, recipe, SkinImageMode::Custom, imageName);
            break;
        }
        default:
            return fail(QStringLiteral("图片组 %1 的模式非法").arg(rid));
        }
    }
    QString nerr;
    if (!eff.normalize(&nerr)) {
        return fail(QStringLiteral("主题配置非法：") + nerr);
    }
    return true;
}

bool SkinStore::validatePngFile(const QString &path, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    const QFileInfo fi(path);
    if (fi.isSymLink()) {
        return fail(QStringLiteral("拒绝符号链接图片文件"));
    }
    if (!fi.exists() || !fi.isFile()) {
        return fail(QStringLiteral("图片文件不存在或不是常规文件"));
    }
    if (fi.size() > kSkinMaxPngBytes) {
        return fail(QStringLiteral("图片文件超过 2 MiB 上限"));
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("无法读取图片文件：") + file.errorString());
    }
    const QByteArray bytes = file.readAll();
    file.close();
    if (bytes.size() > kSkinMaxPngBytes) {
        return fail(QStringLiteral("图片文件超过 2 MiB 上限"));
    }
    QSize size;
    QString perr;
    if (!skinValidatePngBytes(bytes, &size, &perr)) {
        return fail(perr);
    }
    return true;
}

} // namespace t9

// ---------------------------------------------------------------------------
// 离线预览
// ---------------------------------------------------------------------------

namespace t9 {

QImage skinPreviewRoleImage(const SkinDraft &draft, SkinImageRole role, const QString &themeDir, QString *error)
{
    if (error) {
        error->clear();
    }
    const int index = static_cast<int>(role);
    if (index < 0 || index >= kSkinImageRoleCount) {
        if (error) {
            *error = QStringLiteral("未知的图片角色");
        }
        return QImage();
    }
    const SkinImageMode mode = draft.modes[static_cast<size_t>(index)];
    switch (mode) {
    case SkinImageMode::Generated:
        return skinGenerateRoleImage(role, draft.recipes.roles[static_cast<size_t>(index)], error);
    case SkinImageMode::Native:
        return QImage();
    case SkinImageMode::Custom: {
        const SkinCustomImage &ci = draft.customImages[static_cast<size_t>(index)];
        QByteArray bytes;
        if (!ci.data.isEmpty()) {
            bytes = ci.data;
        } else if (!ci.sourcePath.isEmpty()) {
            QFile file(ci.sourcePath);
            if (!file.open(QIODevice::ReadOnly)) {
                if (error) {
                    *error = QStringLiteral("无法读取自定义图片：") + ci.sourcePath;
                }
                return QImage();
            }
            bytes = file.readAll();
            file.close();
        } else {
            const QString fn = draft.theme.value(skinRoleImageKey(role));
            if (fn.isEmpty() || themeDir.isEmpty()) {
                if (error) {
                    *error = QStringLiteral("未提供自定义图片");
                }
                return QImage();
            }
            QString rerr;
            if (!readThemePng(themeDir, fn, &bytes, &rerr)) {
                if (error) {
                    *error = rerr;
                }
                return QImage();
            }
        }
        QString perr;
        if (!skinValidatePngBytes(bytes, nullptr, &perr)) {
            if (error) {
                *error = perr;
            }
            return QImage();
        }
        const QImage image = QImage::fromData(bytes, "PNG");
        if (image.isNull()) {
            if (error) {
                *error = QStringLiteral("自定义图片解码失败");
            }
            return QImage();
        }
        return image;
    }
    }
    if (error) {
        *error = QStringLiteral("未知的图片模式");
    }
    return QImage();
}

} // namespace t9
