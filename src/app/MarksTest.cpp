// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MarksTest.hpp"

#include "RecorderController.hpp"
#include "ScreenMarks.hpp"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>

namespace awesomecam::app {

namespace {

QString describe(const QRect& r)
{
    return QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
}

bool near(const QRect& a, const QRect& b, int slack)
{
    return std::abs(a.left() - b.left()) <= slack && std::abs(a.top() - b.top()) <= slack
           && std::abs(a.right() - b.right()) <= slack && std::abs(a.bottom() - b.bottom()) <= slack;
}

} // namespace

void startMarksTest(QQuickWindow* window)
{
    QObject* page = window->findChild<QObject*>(QStringLiteral("recorderPage"));
    auto* rec = window->findChild<RecorderController*>(QStringLiteral("recorder"));
    auto* displayBox = window->findChild<QObject*>(QStringLiteral("displayBox"));
    auto* windowBox = window->findChild<QObject*>(QStringLiteral("windowBox"));
    auto* sourceRegion = window->findChild<QObject*>(QStringLiteral("sourceRegion"));
    auto* sourceWindow = window->findChild<QObject*>(QStringLiteral("sourceWindow"));
    auto* dimBox = window->findChild<QObject*>(QStringLiteral("dimBox"));
    auto* outlineBox = window->findChild<QObject*>(QStringLiteral("outlineBox"));
    auto* picker = window->findChild<QQuickWindow*>(QStringLiteral("regionPicker"));
    auto* dimmer = window->findChild<QQuickWindow*>(QStringLiteral("regionDimmer"));
    auto* outline = window->findChild<QQuickWindow*>(QStringLiteral("windowOutline"));
    if (page == nullptr || rec == nullptr || displayBox == nullptr || windowBox == nullptr || sourceRegion == nullptr
        || sourceWindow == nullptr || dimBox == nullptr || outlineBox == nullptr || picker == nullptr || dimmer == nullptr
        || outline == nullptr) {
        std::fprintf(stderr, "marks test: the Record tab is missing a part\n");
        QCoreApplication::exit(1);
        return;
    }
    auto failures = std::make_shared<int>(0);
    const auto check = [failures](const QString& step, bool ok, const QString& detail = {}) {
        if (!ok) ++*failures;
        std::printf("%-58s %s%s%s\n", step.toUtf8().constData(), ok ? "ok" : "FAILED", detail.isEmpty() ? "" : "  ",
                    detail.toUtf8().constData());
        std::fflush(stdout);
    };
    // The settings the test changes, put back at the end.
    const bool dimWas = dimBox->property("checked").toBool();
    const bool outlineWas = outlineBox->property("checked").toBool();
    const int displayWas = displayBox->property("currentIndex").toInt();

    using Step = std::function<void()>;
    auto steps = std::make_shared<std::vector<Step>>();
    const QVariantList displays = rec->displays();
    ScreenMarks marks;

    for (int i = 0; i < displays.size(); ++i) {
        const QVariantMap d = displays[i].toMap();
        const int screen = marks.screenAt(d.value(QStringLiteral("x")).toInt() + 1, d.value(QStringLiteral("y")).toInt() + 1);
        steps->push_back([=] {
            sourceRegion->setProperty("checked", true);
            displayBox->setProperty("currentIndex", i);
            page->setProperty("region", QVariantList{});
            QMetaObject::invokeMethod(page, "chooseRegion");
        });
        steps->push_back([=] {
            const auto screens = QGuiApplication::screens();
            const QScreen* want = screen >= 0 ? screens.value(screen) : nullptr;
            check(QStringLiteral("display %1: the region picker covers it").arg(i + 1),
                  want != nullptr && picker->isVisible() && picker->screen() == want && near(picker->geometry(), want->geometry(), 2),
                  want != nullptr ? describe(picker->geometry()) + QStringLiteral(" on ") + picker->screen()->name()
                                        + QStringLiteral(", want ") + describe(want->geometry()) + QStringLiteral(" on ") + want->name()
                                  : QStringLiteral("no screen at the display"));
            picker->setProperty("selection", QRectF(100, 80, 480, 270));
            QVariant value;
            QMetaObject::invokeMethod(picker, "accept", Q_RETURN_ARG(QVariant, value));
        });
        steps->push_back([=] {
            const QScreen* want = screen >= 0 ? QGuiApplication::screens().value(screen) : nullptr;
            check(QStringLiteral("display %1: the dimmer covers it round the region").arg(i + 1),
                  want != nullptr && dimmer->isVisible() && near(dimmer->geometry(), want->geometry(), 2),
                  describe(dimmer->geometry()));
            dimBox->setProperty("checked", false);
        });
        steps->push_back([=] {
            check(QStringLiteral("display %1: Dim outside off hides it").arg(i + 1), !dimmer->isVisible());
            dimBox->setProperty("checked", true);
        });
    }
    // A window: the outline sits just outside it.
    steps->push_back([=] {
        sourceWindow->setProperty("checked", true);
        windowBox->setProperty("currentIndex", 0);
    });
    steps->push_back([=] {
        const QVariantList windows = rec->windows();
        if (windows.isEmpty()) return check(QStringLiteral("a window to outline"), false, QStringLiteral("no windows listed"));
        int chosen = windowBox->property("currentIndex").toInt();
        ScreenMarks m;
        const QRect bounds = m.windowBounds(windows.value(chosen).toMap().value(QStringLiteral("handle")).toString()).toRect();
        if (bounds.isEmpty()) {
            check(QStringLiteral("a minimized or hidden window has no outline"), !outline->isVisible());
            return;
        }
        check(QStringLiteral("the chosen window is outlined"),
              outline->isVisible() && near(outline->geometry(), bounds.adjusted(-6, -6, 6, 6), 3),
              describe(outline->geometry()) + QStringLiteral(", window ") + describe(bounds));
        outlineBox->setProperty("checked", false);
    });
    steps->push_back([=] {
        check(QStringLiteral("Outline it off hides it"), !outline->isVisible());
        outlineBox->setProperty("checked", outlineWas);
        dimBox->setProperty("checked", dimWas);
        displayBox->setProperty("currentIndex", displayWas);
        page->setProperty("region", QVariantList{});
    });

    auto next = std::make_shared<std::function<void(std::size_t)>>();
    *next = [=](std::size_t k) {
        if (k >= steps->size()) {
            std::printf("%s\n", *failures == 0 ? "marks test passed" : "marks test FAILED");
            std::fflush(stdout);
            QCoreApplication::exit(*failures == 0 ? 0 : 1);
            return;
        }
        (*steps)[k]();
        QTimer::singleShot(500, qApp, [next, k] { (*next)(k + 1); });
    };
    QTimer::singleShot(1000, qApp, [next] { (*next)(0); });
}

} // namespace awesomecam::app
