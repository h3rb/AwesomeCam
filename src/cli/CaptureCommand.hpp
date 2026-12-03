// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace camawesome::cli {

// argv[1] is the subcommand name; options start at argv[2].
int runCaptureCommand(int argc, char** argv);
int runPatternCommand(int argc, char** argv);

} // namespace camawesome::cli
