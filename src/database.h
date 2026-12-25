/**
 * @file database.h
 * Permanent storage of matches in a SQLite file.
 */
#pragma once

#include <mutex>
#include <string>
#include <vector>

#include "models.h"

struct sqlite3;

/**
 * Stores matches. Finished matches never change, so each one only ever has to
 * be downloaded once.
 *
 * Thread-safe: each public method holds a lock while it runs.
 * All methods throw std::runtime_error on a database error.
 */
class Database {
public:
    /** Opens (or creates) a database. ":memory:" gives a temporary one. */
    explicit Database(const std::string& path);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool hasMatch(const std::string& matchId);

    /** Saves a match and all its players. Does nothing if already stored. */
    void saveMatch(const Match& match);

    /** Loads every match this player took part in, oldest first. */
    std::vector<Match> loadMatches(const std::string& puuid);

    /** Remembers an account's puuid, so the dashboard also works offline. */
    void savePuuid(const std::string& riotId, const std::string& puuid);

    /** @return the stored puuid for "Name#TAG", or "" if unknown. */
    std::string findPuuid(const std::string& riotId);

private:
    void execute(const char* sql);

    /** Adds a column to a table made by an older version of this program. */
    void addColumnIfMissing(const std::string& table, const std::string& column,
                            const std::string& type);

    sqlite3* db_ = nullptr;
    std::mutex mutex_;
};
