// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreviewBench.hpp"
#include "PreviewItem.hpp"
#include "camawesome/core/BuildInfo.hpp"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QString>

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    const auto& info = camawesome::core::buildInfo();
    QGuiApplication::setApplicationName(QStringLiteral("CamAwesome"));
    QGuiApplication::setOrganizationName(QStringLiteral("Entergalactic LC"));
    QGuiApplication::setApplicationVersion(
        QString::fromUtf8(info.version.data(), static_cast<qsizetype>(info.version.size())));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("CamAwesome. Pass up to four video files to preview them as timeline tracks."));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption hwOption(QStringLiteral("hw"),
                                      QStringLiteral("Preview decoding: software (default; seeks fastest), auto (hardware where available), d3d11va, vaapi."),
                                      QStringLiteral("mode"), QStringLiteral("software"));
    const QCommandLineOption benchOption(QStringLiteral("bench"),
                                         QStringLiteral("Run the preview bench: play for <seconds>, then scrub, print the results and exit."),
                                         QStringLiteral("seconds"));
    const QCommandLineOption reportOption(QStringLiteral("bench-report"), QStringLiteral("Also write the bench results to <file>."),
                                          QStringLiteral("file"));
    const QCommandLineOption sizeOption(QStringLiteral("size"), QStringLiteral("Window size, e.g. 1920x1080."),
                                        QStringLiteral("WxH"), QStringLiteral("1280x800"));
    parser.addOptions({hwOption, benchOption, reportOption, sizeOption});
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Video files, one per track."));
    parser.process(app);

    const QStringList size = parser.value(sizeOption).split(QLatin1Char('x'));
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("appVersion"), QGuiApplication::applicationVersion());
    engine.setInitialProperties({
        {QStringLiteral("initialFiles"), parser.positionalArguments()},
        {QStringLiteral("hardware"), parser.value(hwOption)},
        {QStringLiteral("width"), size.value(0).toInt() > 0 ? size.value(0).toInt() : 1280},
        {QStringLiteral("height"), size.value(1).toInt() > 0 ? size.value(1).toInt() : 800},
    });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(QStringLiteral("CamAwesome"), QStringLiteral("Main"));

    if (parser.isSet(benchOption) && !engine.rootObjects().isEmpty()) {
        auto* preview = engine.rootObjects().constFirst()->findChild<camawesome::app::PreviewItem*>(QStringLiteral("preview"));
        if (preview == nullptr) return 1;
        camawesome::app::PreviewBench::Options opts;
        opts.playSeconds = parser.value(benchOption).toDouble();
        opts.reportPath = parser.value(reportOption);
        auto* bench = new camawesome::app::PreviewBench(preview, opts, &app);
        QObject::connect(bench, &camawesome::app::PreviewBench::finished, &app, [](int code) { QCoreApplication::exit(code); });
        bench->start();
    }
    return QGuiApplication::exec();
}
