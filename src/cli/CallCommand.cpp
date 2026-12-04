// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// camawesome-cli call: one JSON-RPC request to a running app's agent socket.
#include "CallCommand.hpp"

#include "camawesome/core/CommandBus.hpp"

#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstring>
#endif

namespace camawesome::cli {

namespace {

using core::Json;

void usage()
{
    std::cout << "Usage: camawesome-cli call METHOD [PARAMS] [--socket NAME]\n"
                 "       camawesome-cli call --list\n"
                 "\n"
                 "Sends one JSON-RPC request to a running CamAwesome (start it with --agent, or switch\n"
                 "\"Agents\" on in the Preview toolbar) and prints the result as JSON.\n"
                 "  METHOD   a command name (clip.split, record.start, ...), undo, redo or commands.list\n"
                 "  PARAMS   a JSON object, e.g. '{\"clip\":\"c3\",\"at\":2.5}' (default {})\n"
                 "  --list   the commands with their parameters (same as METHOD commands.list)\n"
                 "  --socket the socket name (default camawesome-agent)\n"
                 "Exit status: 0 result, 1 the command was refused, 2 no connection or bad arguments.\n";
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

} // namespace

int runCallCommand(int argc, char** argv)
{
    std::string method;
    std::string params = "{}";
    std::string socket = "camawesome-agent";
    int positional = 0;
    for (int i = 2; i < argc; ++i) {
        const std::string_view a = argv[i];
        if (a == "--help" || a == "-h") {
            usage();
            return 0;
        }
        if (a == "--list") {
            method = "commands.list";
        } else if (a == "--socket" && i + 1 < argc) {
            socket = argv[++i];
        } else if (positional == 0 && method.empty()) {
            method = a;
            ++positional;
        } else if (positional <= 1) {
            params = a;
            positional = 2;
        } else {
            std::cerr << "unexpected argument: " << a << '\n';
            return 2;
        }
    }
    if (method.empty() || socket.empty()) {
        usage();
        return 2;
    }
    Json request = {{"jsonrpc", "2.0"}, {"id", 1}, {"method", method}};
    try {
        request["params"] = Json::parse(params);
    } catch (const Json::exception& e) {
        std::cerr << "PARAMS is not JSON: " << e.what() << '\n';
        return 2;
    }

    Connection c(socket);
    if (!c.ok()) {
        std::cerr << "no CamAwesome is listening on " << socket
                  << " (start it with --agent, or switch \"Agents\" on in the Preview toolbar)\n";
        return 2;
    }
    if (!c.send(request.dump() + "\n")) {
        std::cerr << "could not send the request\n";
        return 2;
    }
    const auto line = c.readLine();
    if (!line) {
        std::cerr << "the app closed the connection without answering\n";
        return 2;
    }
    Json reply;
    try {
        reply = Json::parse(*line);
    } catch (const Json::exception& e) {
        std::cerr << "the app sent something that is not JSON: " << e.what() << '\n';
        return 2;
    }
    if (reply.contains("error")) {
        const Json& e = reply["error"];
        std::cerr << e.value("message", std::string("error")) << " (" << e.value("data", Json::object()).value("code", std::string("error"))
                  << ")\n";
        return 1;
    }
    std::cout << reply.value("result", Json()).dump(2) << '\n';
    return 0;
}

} // namespace camawesome::cli
