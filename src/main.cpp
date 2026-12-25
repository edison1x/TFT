/**
 * @file main.cpp
 * Command line entry point.
 */
#include <cstdlib>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "config.h"
#include "database.h"
#include "demo.h"
#include "server.h"
#include "stats.h"
#include "sync.h"

namespace {

const char* const kUsage =
    "Usage:\n"
    "  tft sync [COUNT]            download your newest matches (default 90)\n"
    "  tft stats                   print a short summary\n"
    "  tft serve [--port N]        open the dashboard server (default port 8080)\n"
    "  tft serve --demo            the same with made-up data; no API key needed\n"
    "\n"
    "Settings are read from config.json and matches are stored in tft.db, both in\n"
    "the current folder.\n";

/** Converts an argument to a whole number in [low, high], or throws. */
int parseNumber(const std::string& text, int low, int high) {
    char* end = nullptr;
    const long value = std::strtol(text.c_str(), &end, 10);
    if (text.empty() || *end != '\0' || value < low || value > high)
        throw std::runtime_error("Expected a number from " + std::to_string(low) + " to " +
                                 std::to_string(high) + ", got \"" + text + "\".");
    return static_cast<int>(value);
}

void runSync(int count) {
    const Config config = loadConfig("config.json");
    Database db("tft.db");
    RiotApi api(config);
    std::cout << "Checking the last " << count << " matches of " << riotId(config) << "...\n";
    const SyncResult result = syncMatches(api, db, config, count, [](int done, int total) {
        std::cout << "\rDownloaded " << done << " / " << total << std::flush;
    });
    std::cout << "\nAdded " << result.added << " new matches";
    if (result.skipped > 0) std::cout << " (" << result.skipped << " could not be read)";
    std::cout << ".\n";
}

void printStats() {
    const Config config = loadConfig("config.json");
    Database db("tft.db");
    const std::string puuid = db.findPuuid(riotId(config));
    const Overview o = computeOverview(db.loadMatches(puuid), puuid);
    if (o.placement.n == 0) {
        std::cout << "No matches stored yet. Run: tft sync\n";
        return;
    }
    std::cout << std::fixed << std::setprecision(2) << riotId(config) << ", "
              << o.placement.n << " matches\n"
              << "Average placement: " << o.placement.mean;
    if (o.placement.hasInterval)
        std::cout << "  (95% interval " << o.placement.low << " to " << o.placement.high << ")";
    std::cout << std::setprecision(1) << "\nTop 4 rate: " << 100 * o.top4Rate.mean << "%"
              << "\nWin rate:   " << 100 * o.winRate.mean << "%\n";
}

void runDashboard(const std::vector<std::string>& args) {
    ServerOptions options;
    options.webDir = TFT_WEB_DIR;
    bool demo = false;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--demo") demo = true;
        else if (args[i] == "--port" && i + 1 < args.size()) options.port = parseNumber(args[++i], 1, 65535);
        else throw std::runtime_error("Unknown option: " + args[i]);
    }
    if (!demo) options.config = loadConfig("config.json");
    // Demo data lives in memory only, so it can never mix with real matches.
    Database db(demo ? ":memory:" : "tft.db");
    if (demo) addDemoMatches(db, 90);
    runServer(db, options);
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    try {
        const std::string command = args.empty() ? "" : args[0];
        if (command == "sync" && args.size() <= 2)
            runSync(args.size() == 2 ? parseNumber(args[1], 1, 1000) : 90);
        else if (command == "stats" && args.size() == 1) printStats();
        else if (command == "serve") runDashboard(args);
        else {
            std::cerr << kUsage;
            return 1;
        }
    } catch (const std::exception& error) {
        std::cerr << "\nError: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
