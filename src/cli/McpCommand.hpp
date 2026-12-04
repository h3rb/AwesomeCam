// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace camawesome::cli {

// camawesome-cli mcp: an MCP server on stdin/stdout that forwards tools to a running app's agent socket.
int runMcpCommand(int argc, char** argv);

} // namespace camawesome::cli
