// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "CrashReports.hpp"

#include "PortableMode.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

#include <csignal>
#include <cstdlib>
#include <exception>

#ifdef _WIN32
#include <windows.h>
// dbghelp.h needs windows.h first.
#include <dbghelp.h>
#include <cwchar>
#endif

namespace camawesome::app {

namespace {

QString crashFolder()
{
    const QString portable = portableRoot();
    return (portable.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : portable + QStringLiteral("/data")) +
           QStringLiteral("/crashes");
}

#ifdef _WIN32
// Everything the handler needs, prepared before any crash: a crashing process may have a broken heap, so
// the handler only formats into these fixed buffers and calls the system.
wchar_t gFolder[MAX_PATH];
wchar_t gVersion[64];
wchar_t gPath[MAX_PATH + 128];

LONG WINAPI writeDump(EXCEPTION_POINTERS* info)
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::swprintf(gPath, sizeof gPath / sizeof gPath[0], L"%ls/camawesome-%ls-%04u%02u%02u-%02u%02u%02u-%lu.dmp", gFolder, gVersion,
                  t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, GetCurrentProcessId());
    HANDLE file = CreateFileW(gPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION e{};
        e.ThreadId = GetCurrentThreadId();
        e.ExceptionPointers = info;
        e.ClientPointers = FALSE;
        // Threads, stacks and the memory they point at: enough to see where and why, without the whole heap
        // (which could hold the user's recordings).
        const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory);
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type, info != nullptr ? &e : nullptr, nullptr, nullptr);
        CloseHandle(file);
    }
    return EXCEPTION_EXECUTE_HANDLER; // end the process without the Windows error dialog
}

// std::terminate (an uncaught C++ exception, a noexcept violation) and abort() become an exception the
// filter sees, so they are reported too.
[[noreturn]] void onTerminate()
{
    RaiseException(0xE0000CA1u, EXCEPTION_NONCONTINUABLE, 0, nullptr);
    std::_Exit(3);
}

void onAbort(int)
{
    onTerminate();
}
#endif

} // namespace

QString CrashReports::install()
{
    const QString dir = crashFolder();
    QDir().mkpath(dir);
    // Keep the newest kKeep reports.
    const QFileInfoList old = QDir(dir).entryInfoList({QStringLiteral("*.dmp")}, QDir::Files, QDir::Time);
    for (qsizetype i = kKeep; i < old.size(); ++i) QFile::remove(old[i].absoluteFilePath());
#ifdef _WIN32
    const std::wstring folder = QDir::toNativeSeparators(dir).toStdWString();
    const std::wstring version = QCoreApplication::applicationVersion().toStdWString();
    wcsncpy_s(gFolder, folder.c_str(), _TRUNCATE);
    wcsncpy_s(gVersion, version.c_str(), _TRUNCATE);
    SetUnhandledExceptionFilter(&writeDump);
    std::set_terminate(&onTerminate);
    std::signal(SIGABRT, &onAbort);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    return dir;
}

void CrashReports::crashForTest()
{
#ifdef _WIN32
    RaiseException(0xE0000CA2u, EXCEPTION_NONCONTINUABLE, 0, nullptr);
#endif
    std::abort();
}

CrashReports::CrashReports(QObject* parent) : QObject(parent)
{
    QSettings settings;
    const QDateTime seen = settings.value(QStringLiteral("crashes/seen")).toDateTime();
    const QFileInfoList reports = QDir(crashFolder()).entryInfoList({QStringLiteral("*.dmp")}, QDir::Files, QDir::Time);
    for (const QFileInfo& f : reports) {
        if (f.size() > 0 && (!seen.isValid() || f.lastModified() > seen)) fresh_.append(f.absoluteFilePath());
    }
}

QString CrashReports::folder() const
{
    return crashFolder();
}

void CrashReports::openFolder() const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(crashFolder()));
}

void CrashReports::dismiss()
{
    QSettings().setValue(QStringLiteral("crashes/seen"), QDateTime::currentDateTime());
    fresh_.clear();
    emit freshChanged();
}

} // namespace camawesome::app
