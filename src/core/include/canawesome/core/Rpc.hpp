// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "canawesome/core/CommandBus.hpp"

#include <optional>
#include <string>

namespace canawesome::core {

// JSON-RPC 2.0 over the command bus, for the agent socket (and the MCP adapter on top of it). Every bus
// command is a method of the same name, with its params as the request's params object. Three more:
//   commands.list  -> bus.describe()
//   undo, redo     -> {"undone"|"redone": label}
// Errors use the JSON-RPC codes where they exist, plus CanAwesome's own codes:
//   -32700 parse error, -32600 invalid request, -32601 unknown method, -32602 invalid params,
//   -32000 the command failed, -32001 nothing to undo, -32002 nothing to redo.
// error.data.code carries the bus's name for it (unknown_command, invalid_params, failed, ...).
namespace rpc {

constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;
constexpr int kFailed = -32000;
constexpr int kNothingToUndo = -32001;
constexpr int kNothingToRedo = -32002;

// Handles one request (or a batch: an array of requests). Returns the response, or nullopt for a
// notification (a request without an id), which gets none. Never throws.
std::optional<Json> handle(CommandBus& bus, const Json& request);

// Parses one line of text and handles it; a line that is not JSON gets a parse error response.
std::optional<std::string> handleLine(CommandBus& bus, const std::string& line);

} // namespace rpc

} // namespace canawesome::core
