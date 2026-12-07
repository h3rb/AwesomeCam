// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// CLI stub. Will drive the command bus (see the dev plan, Architecture).
#include "CallCommand.hpp"
#include "CaptureCommand.hpp"
#include "McpCommand.hpp"
#include "RepairCommand.hpp"
#include "awesomecam/core/BuildInfo.hpp"

#include <iostream>
#include <string_view>

int main(int argc, char** argv)
{
    const std::string_view arg = argc > 1 ? std::string_view{argv[1]} : std::string_view{};

    if (arg == "--version" || arg == "-v") {
        const auto& info = awesomecam::core::buildInfo();
        std::cout << "awesomecam-cli " << info.version << " (" << info.channel << ")\n";
        return 0;
    }
    if (arg == "capture") {
        return awesomecam::cli::runCaptureCommand(argc, argv);
    }
    if (arg == "mcp") {
        return awesomecam::cli::runMcpCommand(argc, argv);
    }
    if (arg == "call") {
        return awesomecam::cli::runCallCommand(argc, argv);
    }
    if (arg == "repair") {
        return awesomecam::cli::runRepairCommand(argc, argv);
    }
    if (arg == "pattern") {
        return awesomecam::cli::runPatternCommand(argc, argv);
    }
    if (!arg.empty() && arg != "--help" && arg != "-h") {
        std::cerr << "unknown argument: " << arg << '\n';
        return 2;
    }
    std::cout << "Usage: awesomecam-cli [--version] [--help]\n"
                 "       awesomecam-cli capture --help\n"
                 "       awesomecam-cli repair IN [OUT]\n"
                 "       awesomecam-cli call METHOD [PARAMS]   (a running app's agent socket; call --help)\n"
                 "       awesomecam-cli mcp                    (MCP server for AI agents; mcp --help)\n";
    return 0;
}
