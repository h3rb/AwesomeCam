// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginStore.hpp"

#include "ExportController.hpp"
#include "PluginPackage.hpp"

#include "awesomecam/plugins/Plugin.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <stdexcept>

namespace awesomecam::app {

namespace {

core::Json schema(const char* text)
{
    return core::Json::parse(text);
}

core::Json readManifest(const QString& folder)
{
    QFile f(QDir(folder).filePath(QStringLiteral("manifest.json")));
    if (!f.open(QIODevice::ReadOnly) || f.size() > kMaxManifestBytes) return core::Json::object();
    core::Json m = core::Json::parse(f.readAll().toStdString(), nullptr, false);
    return m.is_object() ? m : core::Json::object();
}

// What plugins.inspect returns, and what plugins.install checks: the plugin in `folder`, to be installed
// as `name`. Loads it in the sandbox; throws with the reason when it does not work.
core::Json describe(const QString& folder, const QString& name)
{
    std::string title;
    std::string version;
    int api = 1;
    try {
        const auto p = plugins::Plugin::loadFolder(QDir(folder).absolutePath().toStdWString());
        title = p->name();
        version = p->version();
        api = p->api();
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("not a working plugin: ") + e.what());
    }
    const core::Json m = readManifest(folder);
    core::Json params = core::Json::array();
    if (m.contains("params") && m["params"].is_object()) {
        for (const auto& [key, v] : m["params"].items()) {
            core::Json one = {{"name", key}};
            if (v.is_object()) {
                one["type"] = v.value("type", std::string());
                one["description"] = v.value("description", std::string());
            } else {
                one["type"] = v.is_number() ? "number" : v.is_string() ? "string" : v.is_boolean() ? "boolean" : "";
                one["description"] = "";
            }
            params.push_back(one);
        }
    }
    const bool builtin = QDir(ExportController::pluginsDir()).exists(name);
    const QString mine = QDir(ExportController::userPluginsDir()).filePath(name);
    const bool installed = QFile::exists(QDir(mine).filePath(QStringLiteral("manifest.json")));
    const auto str = [&m](const char* key) {
        const auto it = m.find(key);
        return it != m.end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    return {{"name", name.toStdString()},
            {"title", title},
            {"version", version},
            {"api", api},
            {"description", str("description")},
            {"params", params},
            {"builtin", builtin},
            {"installed", installed},
            {"installedVersion", installed ? readManifest(mine).value("version", std::string()) : std::string()},
            {"folder", QDir(folder).absolutePath().toStdString()}};
}

// The plugin a command names: `folder`, or `file` (a .zip, with `inside` naming the folder in it), in
// which case it is unpacked into `scratch`. `name` overrides the name taken from the folder or file.
QString pluginFolder(const core::Json& a, QTemporaryDir& scratch, QString* name)
{
    QString folder;
    if (a.contains("folder")) {
        const QDir from(QString::fromStdString(a["folder"].get<std::string>()));
        if (!from.exists()) throw std::runtime_error("no such folder: " + a["folder"].get<std::string>());
        folder = from.absolutePath();
        *name = from.dirName();
    } else if (a.contains("file")) {
        const QFileInfo file(QString::fromStdString(a["file"].get<std::string>()));
        if (!file.isFile()) throw std::runtime_error("no such file: " + a["file"].get<std::string>());
        if (!scratch.isValid()) throw std::runtime_error("cannot make a temporary folder");
        folder = scratch.filePath(QStringLiteral("plugin"));
        QString why;
        if (!unpackPlugin(file.absoluteFilePath(), QString::fromStdString(a.value("inside", std::string())),
                          plainPluginName(file.completeBaseName()), true, folder, name, &why))
            throw std::runtime_error(file.fileName().toStdString() + ": " + why.toStdString());
    } else {
        throw std::runtime_error("give folder or file");
    }
    if (a.contains("name")) *name = QString::fromStdString(a["name"].get<std::string>());
    if (!isPlainPluginName(*name)) {
        const QString plain = plainPluginName(*name);
        if (plain.isEmpty()) throw std::runtime_error("the plugin's name must use letters, digits, - and _ only");
        *name = plain;
    }
    return folder;
}

constexpr const char* kSourceSchema = R"({"type":"object","properties":{
    "folder":{"type":"string","minLength":1,"description":"a folder holding manifest.json and main.js"},
    "file":{"type":"string","minLength":1,"description":"a .zip holding the plugin"},
    "inside":{"type":"string","description":"with file: the plugin's folder in the zip, when it holds several"},
    "name":{"type":"string","minLength":1,"maxLength":64,"description":"install under this name instead of the folder's or file's"}},
    "additionalProperties":false})";

} // namespace

PluginStore::PluginStore(QObject* parent) : QObject(parent), net_(new QNetworkAccessManager(this)) {}

PluginStore::~PluginStore()
{
    if (reply_ != nullptr) reply_->abort();
}

void PluginStore::addCommands(core::CommandBus& bus)
{
    // Not undoable: they change files, not the project.
    bus.add({"plugins.list", "List the plugins overlay.add can use: [{name, title, version, description, builtin}]",
             schema(R"({"type":"object","additionalProperties":false})"), false},
            [](const core::Json&) {
                core::CommandResult r;
                r.value = core::Json::array();
                const auto addFrom = [&r](const QString& dir, bool builtin) {
                    const QStringList names = QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
                    for (const QString& name : names) {
                        if (!QFile::exists(QDir(dir).filePath(name + QStringLiteral("/manifest.json")))) continue;
                        const core::Json m = readManifest(QDir(dir).filePath(name));
                        const auto str = [&m](const char* key, const std::string& fallback) {
                            const auto it = m.find(key);
                            return it != m.end() && it->is_string() ? it->get<std::string>() : fallback;
                        };
                        r.value.push_back({{"name", name.toStdString()},
                                           {"title", str("name", name.toStdString())},
                                           {"version", str("version", "")},
                                           {"description", str("description", "")},
                                           {"builtin", builtin}});
                    }
                };
                addFrom(ExportController::pluginsDir(), true);
                addFrom(ExportController::userPluginsDir(), false);
                return r;
            });
    bus.add({"plugins.inspect",
             "Check a plugin without adding it: loads it once in the sandbox and says what it is "
             "{name, title, version, api, description, params, builtin, installed, installedVersion}. "
             "Give a folder or a .zip file, as for plugins.install",
             schema(kSourceSchema), false},
            [](const core::Json& a) {
                QTemporaryDir scratch;
                QString name;
                const QString folder = pluginFolder(a, scratch, &name);
                core::CommandResult r;
                r.value = describe(folder, name);
                if (a.contains("file")) r.value.erase("folder"); // the scratch folder is gone when this returns
                return r;
            });
    bus.add({"plugins.install",
             "Add a plugin from a folder holding its manifest.json and main.js, or from a .zip holding one: it is loaded "
             "once in the sandbox to check it, then those two files (and nothing else) are copied into the user's plugins "
             "folder under the folder's name, the zip's name or `name`. Replaces a plugin the user added with that name; "
             "a built-in name is refused. For a GitHub link use plugins.fetch first",
             schema(kSourceSchema), false},
            [](const core::Json& a) {
                QTemporaryDir scratch;
                QString name;
                const QString from = pluginFolder(a, scratch, &name);
                core::Json info = describe(from, name);
                if (info["builtin"].get<bool>()) throw std::runtime_error(name.toStdString() + " is a built-in plugin's name");
                const QDir to(QDir(ExportController::userPluginsDir()).filePath(name));
                if (!QDir().mkpath(to.absolutePath())) throw std::runtime_error("cannot create " + to.absolutePath().toStdString());
                for (const QString& file : {QStringLiteral("manifest.json"), QStringLiteral("main.js")}) {
                    QFile::remove(to.filePath(file));
                    if (!QFile::copy(QDir(from).filePath(file), to.filePath(file)))
                        throw std::runtime_error("cannot copy " + file.toStdString());
                }
                core::CommandResult r;
                r.value = {{"name", name.toStdString()},
                           {"title", info["title"]},
                           {"version", info["version"]},
                           {"replaced", info["installed"]},
                           {"folder", to.absolutePath().toStdString()}};
                return r;
            });
    bus.add({"plugins.remove",
             "Remove a plugin the user added (see plugins.list). Clips that use it stay in the project and draw nothing "
             "until it is added again. Built-in plugins cannot be removed",
             schema(R"({"type":"object","properties":{"name":{"type":"string","minLength":1}},"required":["name"],"additionalProperties":false})"),
             false},
            [](const core::Json& a) {
                const QString name = QString::fromStdString(a["name"].get<std::string>());
                if (!isPlainPluginName(name)) throw std::runtime_error("not a plugin's name: " + name.toStdString());
                QDir dir(QDir(ExportController::userPluginsDir()).filePath(name));
                if (!dir.exists()) {
                    if (QDir(ExportController::pluginsDir()).exists(name))
                        throw std::runtime_error(name.toStdString() + " is built in and cannot be removed");
                    throw std::runtime_error("no plugin you added is called " + name.toStdString());
                }
                if (!dir.removeRecursively()) throw std::runtime_error("cannot remove " + dir.absolutePath().toStdString());
                core::CommandResult r;
                r.value = {{"removed", name.toStdString()}};
                return r;
            });

    bus.add({"plugins.fetch",
             "Download a plugin from a GitHub link in the background: owner/repo, a repository's link, or the link of a "
             "folder in it (https://github.com/owner/repo/tree/branch/folder). See plugins.fetch-status; when it has "
             "finished, its folder and name go to plugins.inspect and plugins.install",
             schema(R"({"type":"object","properties":{"url":{"type":"string","minLength":1}},"required":["url"],"additionalProperties":false})"),
             false},
            [this](const core::Json& a) {
                if (reply_ != nullptr) throw std::runtime_error("a plugin is already downloading");
                const QString url = QString::fromStdString(a["url"].get<std::string>());
                const auto source = parseGitHubLink(url);
                if (!source) throw std::runtime_error("not a GitHub link: give owner/repo or https://github.com/owner/repo/...");
                url_ = url.trimmed();
                inside_ = source->path;
                fallbackName_ = plainPluginName(source->repo);
                error_.clear();
                fetchedName_.clear();
                fetched_.reset();
                received_.clear();
                total_ = 0;
                cancelled_ = false;
                QNetworkRequest request(zipballUrl(*source));
                request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
                request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AwesomeCam"));
                request.setRawHeader("Accept", "application/vnd.github+json");
                request.setTransferTimeout(60'000);
                reply_ = net_->get(request);
                connect(reply_, &QNetworkReply::readyRead, this, [this] {
                    if (reply_ == nullptr) return;
                    received_ += reply_->readAll();
                    total_ = received_.size();
                    if (received_.size() > kMaxDownloadBytes) {
                        error_ = tr("the repository is over %1 MB: link to the plugin's folder, or download it as a zip")
                                     .arg(kMaxDownloadBytes / (1024 * 1024));
                        reply_->abort();
                    }
                    emit fetchChanged();
                });
                connect(reply_, &QNetworkReply::finished, this, &PluginStore::fetchDone);
                emit fetchChanged();
                core::CommandResult r;
                r.value = {{"started", true}, {"repository", (source->owner + QLatin1Char('/') + source->repo).toStdString()},
                           {"ref", source->ref.toStdString()}, {"inside", source->path.toStdString()}};
                return r;
            });
    bus.add({"plugins.fetch-status",
             "How the last plugins.fetch is going: {running, url, received (bytes), error, folder, name}. folder and name "
             "are set once it has finished well",
             schema(R"({"type":"object","additionalProperties":false})"), false},
            [this](const core::Json&) {
                core::CommandResult r;
                const bool ok = fetched_ != nullptr && !fetchedName_.isEmpty();
                r.value = {{"running", reply_ != nullptr},
                           {"url", url_.toStdString()},
                           {"received", total_},
                           {"error", error_.toStdString()},
                           {"folder", ok ? fetched_->filePath(QStringLiteral("plugin")).toStdString() : std::string()},
                           {"name", ok ? fetchedName_.toStdString() : std::string()}};
                return r;
            });
    bus.add({"plugins.fetch-cancel", "Stop the plugin download", schema(R"({"type":"object","additionalProperties":false})"), false},
            [this](const core::Json&) {
                if (reply_ != nullptr) {
                    cancelled_ = true;
                    reply_->abort(); // finished() follows
                }
                core::CommandResult r;
                r.value = {{"running", reply_ != nullptr}};
                return r;
            });
}

void PluginStore::fetchDone()
{
    QNetworkReply* reply = reply_;
    if (reply == nullptr) return;
    reply_ = nullptr;
    reply->deleteLater();
    if (error_.isEmpty()) {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (cancelled_) error_ = tr("cancelled");
        else if (status == 404) error_ = tr("GitHub has nothing at that link: check the owner, repository and branch (private repositories cannot be used)");
        else if (status == 403 || status == 429) error_ = tr("GitHub refused for now (too many downloads from this address): try again later, or download the zip yourself");
        else if (reply->error() != QNetworkReply::NoError) error_ = reply->errorString();
    }
    if (error_.isEmpty()) {
        received_ += reply->readAll();
        total_ = received_.size();
        auto dir = std::make_unique<QTemporaryDir>();
        QString why;
        QString name;
        const QString zip = dir->filePath(QStringLiteral("download.zip"));
        QFile out(zip);
        if (!dir->isValid() || !out.open(QIODevice::WriteOnly) || out.write(received_) != received_.size()) {
            error_ = tr("cannot save the download");
        } else {
            out.close();
            if (!unpackPlugin(zip, inside_, fallbackName_, false, dir->filePath(QStringLiteral("plugin")), &name, &why)) {
                error_ = why;
            } else {
                fetchedName_ = isPlainPluginName(name) ? name : plainPluginName(name);
                if (fetchedName_.isEmpty()) fetchedName_ = fallbackName_;
                fetched_ = std::move(dir);
            }
            QFile::remove(zip);
        }
    }
    received_.clear();
    emit fetchChanged();
}

} // namespace awesomecam::app
