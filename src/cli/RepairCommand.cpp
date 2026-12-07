// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "RepairCommand.hpp"

#include "awesomecam/media/Repair.hpp"

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace awesomecam::cli {

namespace {

// a/b/name.mkv -> a/b/name.repaired.mkv
std::string defaultOutput(const std::string& input)
{
    std::filesystem::path p(input);
    return (p.parent_path() / (p.stem().string() + ".repaired" + p.extension().string())).string();
}

} // namespace

int runRepairCommand(int argc, char** argv)
{
    std::string input, output;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--help" || a == "-h") {
            input.clear();
            break;
        }
        if (input.empty()) input = a;
        else if (output.empty()) output = a;
        else {
            std::cerr << "unexpected argument: " << a << '\n';
            return 2;
        }
    }
    if (input.empty()) {
        std::cout << "Usage: awesomecam-cli repair IN [OUT]\n"
                     "  Rewrites a recording that was cut off (the app or the computer stopped mid-recording)\n"
                     "  into a closed file with its length and seek index, without re-encoding.\n"
                     "  OUT defaults to IN with .repaired before the extension.\n";
        return argc > 2 ? 0 : 2;
    }
    if (output.empty()) output = defaultOutput(input);
    try {
        const auto r = media::repairRecording(input, output);
        std::cout << input << (r.wasFinished ? ": its length was already known; rewritten anyway\n" : ": was cut off (no length in the file)\n");
        for (const auto& t : r.tracks) {
            std::printf("  %-6s %-8s %8.2f s  %llu packets  %s\n", t.kind.c_str(), t.codec.c_str(), t.seconds,
                        static_cast<unsigned long long>(t.packets), t.title.c_str());
        }
        if (r.droppedPackets > 0) std::cout << "  dropped " << r.droppedPackets << " damaged packets at the end\n";
        std::cout << "wrote " << output << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

} // namespace awesomecam::cli
