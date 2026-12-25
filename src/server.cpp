#include "server.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>

#include <httplib.h>

#include "demo.h"
#include "json_output.h"
#include "sync.h"

namespace {

const char* const kJson = "application/json";
const int kRefreshMatches = 50;  // how far back the Refresh button looks
const int kMaxLevel = 12;        // largest board the Trait Ladder page offers
const std::chrono::milliseconds kSolverTime{5000};

/** Reads a whole-number query parameter; 0 if it is missing or not a number. */
int intParam(const httplib::Request& request, const char* name) {
    return std::atoi(request.get_param_value(name).c_str());
}

/** Reads a comma-separated list of whole numbers, e.g. "3,1,4". */
std::vector<int> listParam(const httplib::Request& request, const char* name) {
    std::vector<int> values;
    std::stringstream text(request.get_param_value(name));
    for (std::string part; std::getline(text, part, ',');) values.push_back(std::atoi(part.c_str()));
    return values;
}

/** Deduces the requested set, or the newest one if none was requested. */
SetInfo requestedSet(const httplib::Request& request, const std::vector<Match>& matches) {
    int number = intParam(request, "set");
    if (number == 0)
        for (const Match& m : matches) number = std::max(number, m.setNumber);
    return deduceSet(matches, number);
}

void sendError(httplib::Response& response, int status, const std::string& message) {
    response.status = status;
    response.set_content(messageJson("error", message), kJson);
}

}  // namespace

void runServer(Database& db, const ServerOptions& options) {
    const bool demo = !options.config;
    const std::string player = demo ? "Demo#EUW" : riotId(*options.config);
    auto puuid = [&] { return demo ? std::string(kDemoPuuid) : db.findPuuid(player); };

    // One RiotApi for the server's lifetime, so its rate limiter remembers
    // requests from earlier refreshes. The mutex allows one refresh at a time.
    std::unique_ptr<RiotApi> api;
    if (!demo) api = std::make_unique<RiotApi>(*options.config);
    std::mutex syncMutex;

    httplib::Server server;
    if (!server.set_mount_point("/", options.webDir))
        throw std::runtime_error("Cannot find the dashboard folder: " + options.webDir);

    server.Get("/api/stats", [&](const httplib::Request& request, httplib::Response& response) {
        const Filter filter{intParam(request, "queue"), intParam(request, "set"),
                            intParam(request, "last")};
        const std::string id = puuid();
        response.set_content(statsJson(db.loadMatches(id), id, player, filter, demo), kJson);
    });

    server.Get("/api/match", [&](const httplib::Request& request, httplib::Response& response) {
        const std::string wanted = request.get_param_value("id");
        const std::string id = puuid();
        for (const Match& match : db.loadMatches(id)) {
            if (match.id != wanted) continue;
            response.set_content(matchJson(match, id), kJson);
            return;
        }
        sendError(response, 404, "No such match.");
    });

    server.Get("/api/set", [&](const httplib::Request& request, httplib::Response& response) {
        const std::vector<Match> matches = db.loadMatches(puuid());
        std::set<int> sets;
        for (const Match& m : matches) sets.insert(m.setNumber);
        response.set_content(setJson(requestedSet(request, matches), {sets.begin(), sets.end()}), kJson);
    });

    server.Get("/api/ladder", [&](const httplib::Request& request, httplib::Response& response) {
        LadderQuery query;
        query.maxChampions = intParam(request, "level");
        query.maxCost = intParam(request, "maxCost");
        query.mustInclude = listParam(request, "must");
        query.emblems = listParam(request, "emblems");
        if (query.maxChampions < 1 || query.maxChampions > kMaxLevel)
            return sendError(response, 400, "The number of champions must be from 1 to 12.");
        const SetInfo set = requestedSet(request, db.loadMatches(puuid()));
        try {
            response.set_content(ladderJson(solveLadder(set, query, kSolverTime)), kJson);
        } catch (const std::invalid_argument& error) {
            sendError(response, 400, error.what());
        }
    });

    server.Post("/api/sync", [&](const httplib::Request&, httplib::Response& response) {
        if (demo) return sendError(response, 400, "Demo mode does not contact Riot.");
        std::unique_lock<std::mutex> lock(syncMutex, std::try_to_lock);
        if (!lock) return sendError(response, 409, "A refresh is already running.");
        const SyncResult result = syncMatches(*api, db, *options.config, kRefreshMatches);
        std::string text = std::to_string(result.added) + " new match" + (result.added == 1 ? "" : "es");
        if (result.skipped > 0) text += ", " + std::to_string(result.skipped) + " unreadable";
        response.set_content(messageJson("message", text), kJson);
    });

    // Turns any exception thrown above into a message the dashboard can show.
    server.set_exception_handler([](const httplib::Request&, httplib::Response& response,
                                    std::exception_ptr error) {
        try {
            std::rethrow_exception(error);
        } catch (const std::exception& e) {
            sendError(response, 500, e.what());
        } catch (...) {
            sendError(response, 500, "Unknown error.");
        }
    });

    // By default the library lets two programs share a port, so a second copy would
    // start but never receive a request. Ask for an error instead.
    server.set_socket_options([](socket_t socket) {
#ifdef _WIN32
        const int option = SO_EXCLUSIVEADDRUSE;
#else
        const int option = SO_REUSEADDR;  // on Unix this only allows a quick restart
#endif
        const int yes = 1;
        setsockopt(socket, SOL_SOCKET, option, reinterpret_cast<const char*>(&yes), sizeof(yes));
    });

    // 127.0.0.1 means that only this computer can connect.
    if (!server.bind_to_port("127.0.0.1", options.port))
        throw std::runtime_error("Port " + std::to_string(options.port) +
                                 " is in use. Try: tft serve --port 8081");
    std::cout << "Dashboard: http://localhost:" << options.port << "  (Ctrl+C to stop)" << std::endl;
    server.listen_after_bind();
}
