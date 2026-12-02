// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/core/BuildInfo.hpp"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QString>

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    const auto& info = camawesome::core::buildInfo();
    QGuiApplication::setApplicationName(QStringLiteral("CamAwesome"));
    QGuiApplication::setOrganizationName(QStringLiteral("Entergalactic LC"));
    QGuiApplication::setApplicationVersion(
        QString::fromUtf8(info.version.data(), static_cast<qsizetype>(info.version.size())));

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appVersion"),
                                             QGuiApplication::applicationVersion());
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(QStringLiteral("CamAwesome"), QStringLiteral("Main"));
    return QGuiApplication::exec();
}
