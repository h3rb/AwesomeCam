// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PortableMode.hpp"
#include "FolderMerge.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <cstdio>

namespace awesomecam::app {

QString portableRoot()
{
    const QDir exeDir(QCoreApplication::applicationDirPath());
    for (const QString& dir : {exeDir.absolutePath(), QDir::cleanPath(exeDir.absoluteFilePath(QStringLiteral("..")))}) {
        if (QFileInfo::exists(dir + QStringLiteral("/portable.txt"))) return dir;
    }
    return {};
}

QString enablePortableMode()
{
    const QString root = portableRoot();
    if (root.isEmpty()) return {};

    const QString data = root + QStringLiteral("/data");
    QTemporaryFile probe(data + QStringLiteral("/write-test-XXXXXX"));
    if (!QDir().mkpath(data) || !probe.open()) {
        std::fprintf(stderr, "portable.txt found, but %s cannot be written; using the user profile instead.\n",
                     qPrintable(QDir::toNativeSeparators(data)));
        return {};
    }

    // <data>/settings/<organization>/<application>.ini
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, data + QStringLiteral("/settings"));
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, data + QStringLiteral("/settings"));
    if (qEnvironmentVariableIsEmpty("QML_DISK_CACHE_PATH"))
        qputenv("QML_DISK_CACHE_PATH", QDir::toNativeSeparators(data + QStringLiteral("/cache/qml")).toLocal8Bit());
    return data;
}

QString moveOldAppData()
{
    QStringList moved;
    QSettings now;
    for (const OldPlace& place : kOldPlaces) {
        // Settings: copied key by key, so the registry and INI files (portable mode) both work.
        QSettings old(QSettings::defaultFormat(), QSettings::UserScope, QString::fromLatin1(place.organization),
                      QString::fromLatin1(place.application));
        if (now.allKeys().isEmpty() && !old.allKeys().isEmpty()) {
            for (const QString& key : old.allKeys()) now.setValue(key, old.value(key));
            now.sync();
            if (now.status() == QSettings::NoError) {
                old.clear();
                old.sync();
                if (old.format() == QSettings::IniFormat) { // portable mode: the file and its folder go
                    QFile::remove(old.fileName());
                    QFileInfo(old.fileName()).dir().rmdir(QStringLiteral("."));
                }
                moved << QStringLiteral("settings");
            }
        }

        // The data folder becomes <user data>/AwesomeCam. A portable copy keeps its data beside it, so there
        // is nothing to move.
        if (portableRoot().isEmpty()) {
            const QString target = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
            QDir parent = QFileInfo(target).dir();
            const QString source = QDir::cleanPath(parent.filePath(QString::fromLatin1(place.folder)));
            if (source != QDir::cleanPath(target) && QFileInfo(source).isDir()) {
                // Whole if the new folder does not exist yet; else what it lacks (this version ran before).
                QStringList folders;
                mergeFolder(source, target, folders);
                if (!folders.isEmpty()) moved << QDir::toNativeSeparators(source);
                // What is left empty goes: the old app's folder (if mergeFolder left it), then its company's.
                for (QString f = source; f.startsWith(parent.absolutePath() + QLatin1Char('/')); f = QFileInfo(f).path())
                    if (QFileInfo::exists(f) && (!QDir(f).isEmpty() || !QDir().rmdir(f))) break;
            }
        }
    }
    return moved.join(QStringLiteral(", "));
}

} // namespace awesomecam::app
