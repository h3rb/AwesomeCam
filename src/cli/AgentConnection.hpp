// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstring>
#endif

namespace awesomecam::cli {

// The command line as UTF-8. On Windows argv is in the ANSI code page, which loses anything outside it
// (an ellipsis or an accent in a callout's text), so the arguments are read again as UTF-16.
inline std::vector<std::string> utf8Args(int argc, char** argv)
{
#ifdef _WIN32
    int n = 0;
    LPWSTR* wide = CommandLineToArgvW(GetCommandLineW(), &n);
    if (wide != nullptr && n == argc) {
        std::vector<std::string> out;
        for (int i = 0; i < n; ++i) {
            const int bytes = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s(static_cast<std::size_t>(bytes > 0 ? bytes - 1 : 0), '\0');
            if (bytes > 1) WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, s.data(), bytes, nullptr, nullptr);
            out.push_back(std::move(s));
        }
        LocalFree(wide);
        return out;
    }
    if (wide != nullptr) LocalFree(wide);
#endif
    return {argv, argv + argc};
}

// A connection to the app's QLocalServer: a named pipe on Windows, a Unix socket in the temp folder
// (QDir::tempPath) elsewhere.
class Connection {
public:
    explicit Connection(const std::string& name)
    {
#ifdef _WIN32
        const std::string path = R"(\\.\pipe\)" + name;
        for (int attempt = 0; attempt < 2 && handle_ == INVALID_HANDLE_VALUE; ++attempt) {
            handle_ = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (handle_ == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PIPE_BUSY) WaitNamedPipeA(path.c_str(), 2000);
        }
#else
        const char* tmp = std::getenv("TMPDIR");
        std::string dir = tmp != nullptr && *tmp != '\0' ? tmp : "/tmp";
        while (dir.size() > 1 && dir.back() == '/') dir.pop_back();
        const std::string path = name.front() == '/' ? name : dir + "/" + name;
        fd_ = ::socket(AF_UNIX, SOCK_STREAM, 0);
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        if (fd_ >= 0 && path.size() < sizeof(addr.sun_path)) {
            std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
            if (::connect(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
                ::close(fd_);
                fd_ = -1;
            }
        }
#endif
    }
    ~Connection()
    {
#ifdef _WIN32
        if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
#else
        if (fd_ >= 0) ::close(fd_);
#endif
    }
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    [[nodiscard]] bool ok() const
    {
#ifdef _WIN32
        return handle_ != INVALID_HANDLE_VALUE;
#else
        return fd_ >= 0;
#endif
    }

    bool send(const std::string& data)
    {
        std::size_t sent = 0;
        while (sent < data.size()) {
#ifdef _WIN32
            DWORD n = 0;
            if (!WriteFile(handle_, data.data() + sent, static_cast<DWORD>(data.size() - sent), &n, nullptr)) return false;
#else
            const auto n = ::write(fd_, data.data() + sent, data.size() - sent);
            if (n <= 0) return false;
#endif
            sent += static_cast<std::size_t>(n);
        }
        return true;
    }

    // One line, without its newline; nullopt if the connection closed first.
    std::optional<std::string> readLine()
    {
        std::string line;
        char buf[4096];
        for (;;) {
            const auto nl = pending_.find('\n');
            if (nl != std::string::npos) {
                line = pending_.substr(0, nl);
                pending_.erase(0, nl + 1);
                return line;
            }
#ifdef _WIN32
            DWORD n = 0;
            if (!ReadFile(handle_, buf, sizeof(buf), &n, nullptr) || n == 0) return std::nullopt;
#else
            const auto n = ::read(fd_, buf, sizeof(buf));
            if (n <= 0) return std::nullopt;
#endif
            pending_.append(buf, static_cast<std::size_t>(n));
        }
    }

private:
#ifdef _WIN32
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
    int fd_ = -1;
#endif
    std::string pending_;
};


} // namespace awesomecam::cli
