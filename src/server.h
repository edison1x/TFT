/**
 * @file server.h
 * The local web server behind the dashboard.
 */
#pragma once

#include <optional>
#include <string>

#include "config.h"
#include "database.h"

struct ServerOptions {
    int port = 8080;
    std::string webDir;            ///< folder holding index.html
    std::optional<Config> config;  ///< empty in demo mode
};

/**
 * Serves the dashboard at http://localhost:{port} until the program is stopped.
 *
 *   GET  /api/stats?queue=&set=&last=   statistics (all parameters optional)
 *   GET  /api/match?id=                 every board in one match
 *   GET  /api/set?set=                  champions and traits (default: newest set)
 *   GET  /api/ladder?set=&level=&maxCost=&must=&emblems=
 *                                       Trait Ladder boards; must and emblems are
 *                                       comma-separated indices from /api/set
 *   POST /api/sync                      download new matches from Riot
 *
 * @throws std::runtime_error if the port or web folder cannot be used.
 */
void runServer(Database& db, const ServerOptions& options);
