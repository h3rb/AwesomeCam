// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// CLI stub. Will drive the command bus (see the dev plan, Architecture).
#include "CallCommand.hpp"
#include "CaptureCommand.hpp"
#include "McpCommand.hpp"
#include "RepairCommand.hpp"
#include "camawesome/core/BuildInfo.hpp"

#include <iostream>
#include <string_view>

int main(int argc, char** argv)
{
    const std::string_view arg = argc > 1 ? std::string_view{argv[1]} : std::string_view{};

    if (arg == "--version" || arg == "-v") {
        const auto& info = camawesome::core::buildInfo();
        std::cout << "camawesome-cli " << info.version << " (" << info.channel << ")\n";
        return 0;
    }
    if (arg == "capture") {
        return camawesome::cli::runCaptureCommand(argc, argv);
    }
    if (arg == "mcp") {
        return camawesome::cli::runMcpCommand(argc, argv);
    }
    if (arg == "call") {
        return camawesome::cli::runCallCommand(argc, argv);
    }
    if (arg == "repair") {
        return camawesome::cli::runRepairCommand(argc, argv);
    }
    if (arg == "pattern") {
        return camawesome::cli::runPatternCommand(argc, argv);
    }
    if (!arg.empty() && arg != "--help" && arg != "-h") {
        std::cerr << "unknown argument: " << arg << '\n';
        return 2;
    }
    std::cout << "Usage: camawesome-cli [--version] [--help]\n"
                 "       camawesome-cli capture --help\n"
                 "       camawesome-cli repair IN [OUT]\n"
                 "       camawesome-cli call METHOD [PARAMS]   (a running app's agent socket; call --help)\n"
                 "       camawesome-cli mcp                    (MCP server for AI agents; mcp --help)\n";
    return 0;
}
