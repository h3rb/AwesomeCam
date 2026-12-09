// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginPackage.hpp"

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtCore/private/qzipwriter_p.h>

#include <utility>
#include <vector>

using namespace awesomecam::app;

namespace {

QString zipOf(const QTemporaryDir& tmp, const std::vector<std::pair<QString, QByteArray>>& files)
{
    const QString path = tmp.filePath(QStringLiteral("test.zip"));
    QFile::remove(path);
    QZipWriter w(path);
    for (const auto& [name, data] : files) w.addFile(name, data);
    w.close();
    return path;
}

QByteArray readAll(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

const QByteArray kManifest = R"({"name":"Test","version":"1.0.0"})";
const QByteArray kScript = "function render(t, p) { return []; }";

} // namespace

TEST_CASE("GitHub links name a repository, a ref and a folder", "[plugins][app]")
{
    auto g = parseGitHubLink(QStringLiteral("owner/repo"));
    REQUIRE(g);
    CHECK(g->owner == QStringLiteral("owner"));
    CHECK(g->repo == QStringLiteral("repo"));
    CHECK(g->ref.isEmpty());
    CHECK(g->path.isEmpty());

    g = parseGitHubLink(QStringLiteral("  https://github.com/owner/repo.git  "));
    REQUIRE(g);
    CHECK(g->repo == QStringLiteral("repo"));

    g = parseGitHubLink(QStringLiteral("https://www.github.com/owner/my.repo/tree/v2/plugins/glow/?tab=readme"));
    REQUIRE(g);
    CHECK(g->repo == QStringLiteral("my.repo"));
    CHECK(g->ref == QStringLiteral("v2"));
    CHECK(g->path == QStringLiteral("plugins/glow"));

    g = parseGitHubLink(QStringLiteral("github.com/owner/repo/blob/main/glow/manifest.json"));
    REQUIRE(g);
    CHECK(g->ref == QStringLiteral("main"));
    CHECK(g->path == QStringLiteral("glow"));

    CHECK_FALSE(parseGitHubLink(QStringLiteral("https://gitlab.com/owner/repo")));
    CHECK_FALSE(parseGitHubLink(QStringLiteral("C:/plugins/glow")));
    CHECK_FALSE(parseGitHubLink(QStringLiteral("a/b/c")));
    CHECK_FALSE(parseGitHubLink(QStringLiteral("owner")));
    CHECK_FALSE(parseGitHubLink(QStringLiteral("https://github.com/owner/repo/issues/3")));
    CHECK_FALSE(parseGitHubLink(QStringLiteral("https://github.com/owner/repo/tree/main/../x")));

    CHECK(zipballUrl({QStringLiteral("o"), QStringLiteral("r"), {}, {}}).toString() == QStringLiteral("https://api.github.com/repos/o/r/zipball"));
    CHECK(zipballUrl({QStringLiteral("o"), QStringLiteral("r"), QStringLiteral("v1"), {}}).toString() ==
          QStringLiteral("https://api.github.com/repos/o/r/zipball/v1"));
}

TEST_CASE("Plugin names are made plain", "[plugins][app]")
{
    CHECK(isPlainPluginName(QStringLiteral("glow_2-b")));
    CHECK_FALSE(isPlainPluginName(QStringLiteral("glow 2")));
    CHECK_FALSE(isPlainPluginName(QString()));
    CHECK(plainPluginName(QStringLiteral("My Glow (v2)")) == QStringLiteral("My-Glow-v2"));
    CHECK(plainPluginName(QStringLiteral("...")).isEmpty());
    CHECK(plainPluginName(QString(100, QLatin1Char('a'))).size() == 64);
}

TEST_CASE("A plugin is unpacked from a zip, and only its two files", "[plugins][app]")
{
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QString name;
    QString why;

    SECTION("at the top of the zip")
    {
        const QString zip = zipOf(tmp, {{"manifest.json", kManifest}, {"main.js", kScript}, {"README.md", "hi"}});
        const QString to = tmp.filePath(QStringLiteral("out"));
        REQUIRE(unpackPlugin(zip, {}, QStringLiteral("fallback"), false, to, &name, &why));
        CHECK(name == QStringLiteral("fallback"));
        CHECK(readAll(QDir(to).filePath(QStringLiteral("manifest.json"))) == kManifest);
        CHECK(readAll(QDir(to).filePath(QStringLiteral("main.js"))) == kScript);
        CHECK(QDir(to).entryList(QDir::Files).size() == 2);
    }
    SECTION("in GitHub's top folder")
    {
        const QString zip = zipOf(tmp, {{"owner-repo-abc123/manifest.json", kManifest}, {"owner-repo-abc123/main.js", kScript}});
        REQUIRE(unpackPlugin(zip, {}, QStringLiteral("repo"), false, tmp.filePath(QStringLiteral("out")), &name, &why));
        CHECK(name == QStringLiteral("repo"));
    }
    SECTION("with '\\' in the names, as Windows PowerShell 5 writes them")
    {
        // QZipWriter turns '\' into '/', so write '|' and swap it for '\' in the zip's bytes.
        const QString zip = zipOf(tmp, {{"step|manifest.json", kManifest}, {"step|main.js", kScript}});
        {
            QFile f(zip);
            REQUIRE(f.open(QIODevice::ReadWrite));
            QByteArray bytes = f.readAll();
            bytes.replace("step|", "step\\");
            f.seek(0);
            f.write(bytes);
        }
        const QString to = tmp.filePath(QStringLiteral("out"));
        REQUIRE(unpackPlugin(zip, {}, QStringLiteral("fallback"), true, to, &name, &why));
        CHECK(name == QStringLiteral("step"));
        CHECK(readAll(QDir(to).filePath(QStringLiteral("manifest.json"))) == kManifest);
        CHECK(readAll(QDir(to).filePath(QStringLiteral("main.js"))) == kScript);
    }
    SECTION("the only plugin, deeper in")
    {
        const QString zip = zipOf(tmp, {{"top/plugins/glow/manifest.json", kManifest}, {"top/plugins/glow/main.js", kScript},
                                        {"top/README.md", "hi"}});
        REQUIRE(unpackPlugin(zip, {}, QStringLiteral("repo"), false, tmp.filePath(QStringLiteral("out")), &name, &why));
        CHECK(name == QStringLiteral("glow"));
    }
    SECTION("several plugins need a folder")
    {
        const QString zip = zipOf(tmp, {{"top/a/manifest.json", kManifest}, {"top/a/main.js", kScript},
                                        {"top/b/manifest.json", kManifest}, {"top/b/main.js", kScript}});
        CHECK_FALSE(unpackPlugin(zip, {}, QStringLiteral("repo"), false, tmp.filePath(QStringLiteral("out")), &name, &why));
        CHECK(why.contains(QStringLiteral("2 plugins")));
        REQUIRE(unpackPlugin(zip, QStringLiteral("/b/"), QStringLiteral("repo"), false, tmp.filePath(QStringLiteral("out")), &name, &why));
        CHECK(name == QStringLiteral("b"));
        CHECK_FALSE(unpackPlugin(zip, QStringLiteral("c"), QStringLiteral("repo"), false, tmp.filePath(QStringLiteral("out2")), &name, &why));
        CHECK_FALSE(unpackPlugin(zip, QStringLiteral("../a"), QStringLiteral("repo"), false, tmp.filePath(QStringLiteral("out2")), &name, &why));
    }
    SECTION("no plugin, not a zip, too big")
    {
        QString zip = zipOf(tmp, {{"manifest.json", kManifest}});
        CHECK_FALSE(unpackPlugin(zip, {}, QStringLiteral("x"), false, tmp.filePath(QStringLiteral("out")), &name, &why));
        CHECK(why.contains(QStringLiteral("no plugin")));

        const QString junk = tmp.filePath(QStringLiteral("junk.zip"));
        QFile f(junk);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("not a zip at all");
        f.close();
        CHECK_FALSE(unpackPlugin(junk, {}, QStringLiteral("x"), false, tmp.filePath(QStringLiteral("out")), &name, &why));

        zip = zipOf(tmp, {{"manifest.json", kManifest}, {"main.js", QByteArray(kMaxScriptBytes + 1, ' ')}});
        CHECK_FALSE(unpackPlugin(zip, {}, QStringLiteral("x"), false, tmp.filePath(QStringLiteral("out3")), &name, &why));
        CHECK(why.contains(QStringLiteral("main.js")));
        CHECK_FALSE(QFile::exists(tmp.filePath(QStringLiteral("out3/manifest.json"))));
    }
}
