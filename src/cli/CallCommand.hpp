// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace awesomecam::cli {

// awesomecam-cli call METHOD [PARAMS]: one JSON-RPC request to a running app's agent socket.
int runCallCommand(int argc, char** argv);

} // namespace awesomecam::cli
