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

namespace canawesome::app {

namespace {

QString describe(const QRect& r)
{
    return QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
}

// A window the Record tab made for one display, by asking the QML item that owns it (they are made on demand).
QQuickWindow* windowOf(QObject* owner, const char* method, int display)
{
    QVariant value;
    QMetaObject::invokeMethod(owner, method, Q_RETURN_ARG(QVariant, value), Q_ARG(QVariant, display));
    return qobject_cast<QQuickWindow*>(value.value<QObject*>());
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
    auto* picker = window->findChild<QObject*>(QStringLiteral("regionPicker"));
    auto* marksItem = window->findChild<QObject*>(QStringLiteral("recordMarks"));
    auto* outline = window->findChild<QQuickWindow*>(QStringLiteral("windowOutline"));
    if (page == nullptr || rec == nullptr || displayBox == nullptr || windowBox == nullptr || sourceRegion == nullptr
        || sourceWindow == nullptr || dimBox == nullptr || outlineBox == nullptr || picker == nullptr || marksItem == nullptr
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

    const auto screenOf = [](const QVariantMap& d) {
        ScreenMarks m;
        const int i = m.screenAt(d.value(QStringLiteral("x")).toInt() + 1, d.value(QStringLiteral("y")).toInt() + 1);
        return i >= 0 ? QGuiApplication::screens().value(i) : nullptr;
    };
    const auto value = [](const QVariantMap& d, const char* key) { return d.value(QString::fromLatin1(key)).toInt(); };
    const auto pick = [picker](const QRect& r) {
        picker->setProperty("selection", QRectF(r));
        QVariant result;
        QMetaObject::invokeMethod(picker, "accept", Q_RETURN_ARG(QVariant, result));
    };
    // The dimmers showing, as display indices; every one must cover its display.
    const auto dimmed = [=](QString* detail) {
        QList<int> shown;
        for (const QVariant& v : displays) {
            const QVariantMap d = v.toMap();
            QQuickWindow* w = windowOf(marksItem, "dimmerFor", value(d, "index"));
            if (w == nullptr || !w->isVisible()) continue;
            const QScreen* want = screenOf(d);
            if (want == nullptr || !near(w->geometry(), want->geometry(), 2))
                *detail += QStringLiteral(" dimmer %1 at %2;").arg(value(d, "index")).arg(describe(w->geometry()));
            shown << value(d, "index");
        }
        return shown;
    };

    for (int i = 0; i < displays.size(); ++i) {
        const QVariantMap d = displays[i].toMap();
        steps->push_back([=] {
            sourceRegion->setProperty("checked", true);
            displayBox->setProperty("currentIndex", i);
            page->setProperty("region", QVariantList{});
            QMetaObject::invokeMethod(page, "chooseRegion");
        });
        steps->push_back([=] {
            // Every display is covered, whichever the Display box names (issue: only the main one was).
            QString detail;
            bool ok = true;
            for (const QVariant& v : displays) {
                const QVariantMap e = v.toMap();
                QQuickWindow* w = windowOf(picker, "windowFor", value(e, "index"));
                const QScreen* want = screenOf(e);
                const bool covers = w != nullptr && w->isVisible() && want != nullptr && w->screen() == want
                                    && near(w->geometry(), want->geometry(), 2);
                ok = ok && covers;
                if (!covers)
                    detail += QStringLiteral(" display %1: %2;").arg(value(e, "index") + 1)
                                  .arg(w != nullptr ? describe(w->geometry()) + QStringLiteral(" on ") + w->screen()->name()
                                                    : QStringLiteral("no window"));
            }
            const bool hint = picker->property("hintDisplay").toInt() == value(d, "index");
            check(QStringLiteral("display %1 chosen: the picker covers every display").arg(i + 1), ok, detail);
            check(QStringLiteral("display %1 chosen: its hint shows there").arg(i + 1), hint);
            pick(QRect(value(d, "x") + 100, value(d, "y") + 80, 480, 270));
        });
        steps->push_back([=] {
            const QVariantList region = page->property("region").toList();
            const bool where = region.size() == 4 && region[0].toInt() == value(d, "x") + 100 && region[1].toInt() == value(d, "y") + 80;
            check(QStringLiteral("display %1: the region is where it was dragged").arg(i + 1), where,
                  region.size() == 4 ? QStringLiteral("%1,%2").arg(region[0].toInt()).arg(region[1].toInt()) : QStringLiteral("none"));
            QString detail;
            const QList<int> shown = dimmed(&detail);
            check(QStringLiteral("display %1: the dimmer covers it round the region").arg(i + 1),
                  detail.isEmpty() && shown.contains(value(d, "index")), detail);
            dimBox->setProperty("checked", false);
        });
        steps->push_back([=] {
            QString detail;
            check(QStringLiteral("display %1: Dim outside off hides it").arg(i + 1), dimmed(&detail).isEmpty());
            dimBox->setProperty("checked", true);
        });
    }
    // A region across the first two displays: from the middle of one to the middle of the other.
    if (displays.size() >= 2) {
        const QVariantMap a = displays[0].toMap(), b = displays[1].toMap();
        const QPoint ca(value(a, "x") + value(a, "width") / 2, value(a, "y") + value(a, "height") / 2);
        const QPoint cb(value(b, "x") + value(b, "width") / 2, value(b, "y") + value(b, "height") / 2);
        const QRect across = QRect(ca, cb).normalized().adjusted(0, -120, 0, 120);
        steps->push_back([=] {
            sourceRegion->setProperty("checked", true);
            displayBox->setProperty("currentIndex", 0);
            QMetaObject::invokeMethod(page, "chooseRegion");
        });
        steps->push_back([=] { pick(across); });
        steps->push_back([=] {
            const QVariantList region = page->property("region").toList();
            check(QStringLiteral("a region across two displays is kept whole"),
                  region.size() == 4 && region[2].toInt() == (across.width() & ~1) && region[3].toInt() == (across.height() & ~1),
                  region.size() == 4 ? QStringLiteral("%1 x %2").arg(region[2].toInt()).arg(region[3].toInt()) : QStringLiteral("none"));
            QString detail;
            const QList<int> shown = dimmed(&detail);
            check(QStringLiteral("a region across two displays dims both"),
                  detail.isEmpty() && shown.contains(value(a, "index")) && shown.contains(value(b, "index")), detail);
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

} // namespace canawesome::app
