// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// CamAwesome.exe at the top of the portable ZIP: starts bin\camawesome.exe with the same arguments and
// working folder, so people double-click one obvious file instead of looking inside bin\.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

namespace {

std::wstring modulePath()
{
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (n == 0) return {};
        if (n < path.size()) {
            path.resize(n);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

// The command line after the program name, unparsed, so quoting reaches the app exactly as typed.
const wchar_t* argumentsOf(const wchar_t* cmd)
{
    if (*cmd == L'"') {
        ++cmd;
        while (*cmd != L'\0' && *cmd != L'"') ++cmd;
        if (*cmd == L'"') ++cmd;
    } else {
        while (*cmd != L'\0' && *cmd != L' ' && *cmd != L'\t') ++cmd;
    }
    while (*cmd == L' ' || *cmd == L'\t') ++cmd;
    return cmd;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    const std::wstring self = modulePath();
    const std::wstring::size_type slash = self.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return 1;
    const std::wstring app = self.substr(0, slash) + L"\\bin\\camawesome.exe";

    const std::wstring args = argumentsOf(GetCommandLineW());
    std::wstring cmd = L"\"" + app + L"\"";
    if (!args.empty()) cmd += L" " + args;

    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    AllowSetForegroundWindow(ASFW_ANY);   // let the app's window come to the front
    if (!CreateProcessW(app.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        const std::wstring text = L"Could not start " + app +
                                  L"\n\nKeep CamAwesome.exe in the same folder as the bin folder it came with.";
        MessageBoxW(nullptr, text.c_str(), L"CamAwesome", MB_OK | MB_ICONERROR);
        return 1;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
