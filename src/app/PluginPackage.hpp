// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QUrl>

#include <optional>

namespace awesomecam::app {

// Where a plugin comes from when someone adds their own: a folder, a .zip file or a GitHub link
// (docs/dev/plugins.md, "Adding your own"). Only Qt Core, so the tests can use it without the app.

// A plugin on GitHub: a repository, optionally a branch, tag or commit (ref) and a folder inside it.
struct GitHubSource {
    QString owner;
    QString repo;
    QString ref;  // empty: the repository's default branch
    QString path; // folder inside the repository, no leading or trailing '/'; empty: the top
};

// Reads "owner/repo", "github.com/owner/repo", "https://github.com/owner/repo(.git)" and
// "https://github.com/owner/repo/tree/<ref>/<folder...>". A ref with '/' in it reads as ref plus folder,
// so name such a branch by its commit instead. Nothing else is a GitHub link.
std::optional<GitHubSource> parseGitHubLink(const QString& text);

// The archive of the source's ref (the default branch when there is none), from GitHub's API.
QUrl zipballUrl(const GitHubSource& source);

// A name that may be a plugin's folder name: letters, digits, '-' and '_', 1 to 64 of them.
bool isPlainPluginName(const QString& name);
// `text` with every other character turned into '-' and cut to 64; empty if nothing usable is left.
QString plainPluginName(const QString& text);

// The largest manifest.json and main.js unpackPlugin accepts.
inline constexpr qint64 kMaxManifestBytes = 256 * 1024;
inline constexpr qint64 kMaxScriptBytes = 4 * 1024 * 1024;

// Writes the manifest.json and main.js of one plugin in the zip at `zipPath` to the folder `to`, and
// nothing else from the zip. The plugin is the folder `inside` (relative to the zip's top, or to its only
// top folder, as GitHub's archives have), or when `inside` is empty: the top itself, else the only folder
// in the zip with both files. `name` gets that folder's name; for a plugin at the top, or in the only top
// folder, it gets `fallbackName`, or that top folder's name when `nameTopFolder` is set and there is one
// (a zip someone made of a plugin folder; GitHub's top folder is named after the commit, not the plugin).
// False with `why` set when the zip cannot be read, holds no plugin there, holds several and no `inside`
// says which, or a file is over its size limit.
bool unpackPlugin(const QString& zipPath, const QString& inside, const QString& fallbackName, bool nameTopFolder, const QString& to,
                  QString* name, QString* why);

} // namespace awesomecam::app
