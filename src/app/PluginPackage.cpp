// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginPackage.hpp"

#include <QDir>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringList>
#include <QtCore/private/qzipreader_p.h>

namespace awesomecam::app {

namespace {

// GitHub's own rules, a little looser: names of letters, digits, '.', '-' and '_'.
bool isGitHubName(const QString& s)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_.-]{1,100}$"));
    return re.match(s).hasMatch() && s != QStringLiteral(".") && s != QStringLiteral("..");
}

QString trimSlashes(QString s)
{
    s.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (s.startsWith(QLatin1Char('/'))) s.remove(0, 1);
    while (s.endsWith(QLatin1Char('/'))) s.chop(1);
    return s;
}

} // namespace

std::optional<GitHubSource> parseGitHubLink(const QString& text)
{
    QString s = text.trimmed();
    static const QRegularExpression scheme(QStringLiteral("^https?://"), QRegularExpression::CaseInsensitiveOption);
    s.remove(scheme);
    static const QRegularExpression host(QStringLiteral("^(www\\.)?github\\.com/"), QRegularExpression::CaseInsensitiveOption);
    const bool hadHost = host.match(s).hasMatch();
    s.remove(host);
    if (!hadHost && s.contains(QLatin1Char(':'))) return std::nullopt; // another site, or a Windows path
    // Query and fragment say nothing about which files.
    const qsizetype cut = s.indexOf(QRegularExpression(QStringLiteral("[?#]")));
    if (cut >= 0) s.truncate(cut);
    const QStringList parts = trimSlashes(s).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.size() < 2) return std::nullopt;
    if (!hadHost && parts.size() != 2) return std::nullopt; // "a/b/c" is a path, not owner/repo
    GitHubSource g;
    g.owner = parts[0];
    g.repo = parts[1];
    if (g.repo.endsWith(QStringLiteral(".git"), Qt::CaseInsensitive)) g.repo.chop(4);
    if (!isGitHubName(g.owner) || !isGitHubName(g.repo)) return std::nullopt;
    if (parts.size() == 2) return g;
    if (parts.size() < 4 || (parts[2] != QStringLiteral("tree") && parts[2] != QStringLiteral("blob"))) return std::nullopt;
    g.ref = parts[3];
    if (g.ref.contains(QStringLiteral(".."))) return std::nullopt;
    QStringList rest = parts.mid(4);
    // A link to the manifest or the script itself means its folder.
    if (parts[2] == QStringLiteral("blob") && !rest.isEmpty()) rest.removeLast();
    for (const QString& p : rest)
        if (p == QStringLiteral("..") || p == QStringLiteral(".")) return std::nullopt;
    g.path = rest.join(QLatin1Char('/'));
    return g;
}

QUrl zipballUrl(const GitHubSource& source)
{
    QString path = QStringLiteral("/repos/%1/%2/zipball").arg(source.owner, source.repo);
    if (!source.ref.isEmpty()) path += QLatin1Char('/') + QString::fromLatin1(QUrl::toPercentEncoding(source.ref));
    QUrl url;
    url.setScheme(QStringLiteral("https"));
    url.setHost(QStringLiteral("api.github.com"));
    url.setPath(path, QUrl::TolerantMode);
    return url;
}

bool isPlainPluginName(const QString& name)
{
    static const QRegularExpression plain(QStringLiteral("^[A-Za-z0-9_-]{1,64}$"));
    return plain.match(name).hasMatch();
}

QString plainPluginName(const QString& text)
{
    QString out;
    for (const QChar c : text) {
        const bool ok = (c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('A') && c <= QLatin1Char('Z')) ||
                        (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || c == QLatin1Char('-') || c == QLatin1Char('_');
        out += ok ? c : QLatin1Char('-');
    }
    static const QRegularExpression dashes(QStringLiteral("-{2,}"));
    out.replace(dashes, QStringLiteral("-"));
    while (out.startsWith(QLatin1Char('-'))) out.remove(0, 1);
    while (out.endsWith(QLatin1Char('-'))) out.chop(1);
    return out.left(64);
}

bool unpackPlugin(const QString& zipPath, const QString& inside, const QString& fallbackName, bool nameTopFolder, const QString& to,
                  QString* name, QString* why)
{
    QZipReader zip(zipPath);
    if (!zip.isReadable() || zip.status() != QZipReader::NoError) {
        *why = QStringLiteral("not a zip file this app can read");
        return false;
    }
    const QList<QZipReader::FileInfo> entries = zip.fileInfoList();
    if (entries.isEmpty()) {
        *why = QStringLiteral("the zip is empty");
        return false;
    }
    // Files by their path in the zip, with their unpacked size. QZipReader lists paths with '/' even when the
    // zip has '\' (Windows PowerShell 5 writes those), but fileData() wants the name as stored: see read below.
    QMap<QString, qint64> files;
    for (const auto& e : entries)
        if (e.isFile) files.insert(trimSlashes(e.filePath), e.size);

    // GitHub's archives, and many hand-made zips, hold one folder at the top: look inside it.
    QString top;
    {
        QString first;
        bool one = true;
        for (auto it = files.cbegin(); it != files.cend() && one; ++it) {
            const qsizetype slash = it.key().indexOf(QLatin1Char('/'));
            const QString head = slash < 0 ? QString() : it.key().left(slash);
            if (head.isEmpty()) one = false;
            else if (first.isEmpty()) first = head;
            else if (head != first) one = false;
        }
        if (one && !first.isEmpty()) top = first + QLatin1Char('/');
    }
    const auto hasPlugin = [&files](const QString& dir) {
        return files.contains(dir + QStringLiteral("manifest.json")) && files.contains(dir + QStringLiteral("main.js"));
    };

    QString dir; // the plugin's folder in the zip, with a trailing '/', or empty for the zip's top
    const QString wanted = trimSlashes(inside);
    if (!wanted.isEmpty()) {
        for (const QString& part : wanted.split(QLatin1Char('/')))
            if (part == QStringLiteral("..") || part == QStringLiteral(".")) {
                *why = QStringLiteral("the folder inside the zip cannot contain . or ..");
                return false;
            }
        dir = top + wanted + QLatin1Char('/');
        if (!hasPlugin(dir)) {
            *why = QStringLiteral("there is no manifest.json and main.js in %1").arg(wanted);
            return false;
        }
    } else if (hasPlugin(top)) {
        dir = top;
    } else {
        QStringList found;
        for (auto it = files.cbegin(); it != files.cend(); ++it) {
            if (!it.key().endsWith(QStringLiteral("manifest.json"))) continue;
            const QString d = it.key().chopped(QStringLiteral("manifest.json").size());
            if ((d.isEmpty() || d.endsWith(QLatin1Char('/'))) && hasPlugin(d)) found << d;
        }
        if (found.isEmpty()) {
            *why = QStringLiteral("there is no plugin in it (a folder with manifest.json and main.js)");
            return false;
        }
        if (found.size() > 1) {
            QStringList shown;
            for (const QString& d : found) shown << trimSlashes(d.mid(top.size()));
            *why = QStringLiteral("it holds %1 plugins (%2): say which folder").arg(found.size()).arg(shown.join(QStringLiteral(", ")));
            return false;
        }
        dir = found.front();
    }

    const QString base = trimSlashes(dir.mid(dir.startsWith(top) ? top.size() : 0));
    if (!base.isEmpty()) *name = base.section(QLatin1Char('/'), -1);
    else if (nameTopFolder && !top.isEmpty()) *name = top.chopped(1);
    else *name = fallbackName;

    struct Part {
        const char* file;
        qint64 limit;
    };
    const Part parts[] = {{"manifest.json", kMaxManifestBytes}, {"main.js", kMaxScriptBytes}};
    for (const Part& p : parts) {
        const QString path = dir + QLatin1String(p.file);
        if (files.value(path) > p.limit) {
            *why = QStringLiteral("%1 is over %2 KB").arg(QLatin1String(p.file)).arg(p.limit / 1024);
            return false;
        }
    }
    if (!QDir().mkpath(to)) {
        *why = QStringLiteral("cannot create %1").arg(QDir::toNativeSeparators(to));
        return false;
    }
    for (const Part& p : parts) {
        const QString path = dir + QLatin1String(p.file);
        QByteArray data = zip.fileData(path);
        if (data.isEmpty() && files.value(path) > 0) data = zip.fileData(QString(path).replace(QLatin1Char('/'), QLatin1Char('\\')));
        if (data.isEmpty() && files.value(path) > 0) {
            *why = QStringLiteral("cannot unpack %1 (damaged zip, or a compression this app cannot read)").arg(QLatin1String(p.file));
            return false;
        }
        if (data.size() > p.limit) { // the zip's directory said less than it holds
            *why = QStringLiteral("%1 is over %2 KB").arg(QLatin1String(p.file)).arg(p.limit / 1024);
            return false;
        }
        QSaveFile out(QDir(to).filePath(QLatin1String(p.file)));
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
            *why = QStringLiteral("cannot write %1").arg(QDir::toNativeSeparators(out.fileName()));
            return false;
        }
    }
    return true;
}

} // namespace awesomecam::app
