// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PortableMode.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryFile>
#include <cstdio>

namespace camawesome::app {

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

} // namespace camawesome::app
