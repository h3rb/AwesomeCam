// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// CLI stub. Will drive the command bus (see the dev plan, Architecture).
#include "CallCommand.hpp"
#include "CaptureCommand.hpp"
#include "McpCommand.hpp"
#include "RepairCommand.hpp"
#include "canawesome/core/BuildInfo.hpp"

#include <iostream>
#include <string_view>

int main(int argc, char** argv)
{
    const std::string_view arg = argc > 1 ? std::string_view{argv[1]} : std::string_view{};

    if (arg == "--version" || arg == "-v") {
        const auto& info = canawesome::core::buildInfo();
        std::cout << "canawesome-cli " << info.version << " (" << info.channel << ")\n";
        return 0;
    }
    if (arg == "capture") {
        return canawesome::cli::runCaptureCommand(argc, argv);
    }
    if (arg == "mcp") {
        return canawesome::cli::runMcpCommand(argc, argv);
    }
    if (arg == "call") {
        return canawesome::cli::runCallCommand(argc, argv);
    }
    if (arg == "repair") {
        return canawesome::cli::runRepairCommand(argc, argv);
    }
    if (arg == "pattern") {
        return canawesome::cli::runPatternCommand(argc, argv);
    }
    if (!arg.empty() && arg != "--help" && arg != "-h") {
        std::cerr << "unknown argument: " << arg << '\n';
        return 2;
    }
    std::cout << "Usage: canawesome-cli [--version] [--help]\n"
                 "       canawesome-cli capture --help\n"
                 "       canawesome-cli repair IN [OUT]\n"
                 "       canawesome-cli call METHOD [PARAMS]   (a running app's agent socket; call --help)\n"
                 "       canawesome-cli mcp                    (MCP server for AI agents; mcp --help)\n";
    return 0;
}
