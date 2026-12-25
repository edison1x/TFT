/**
 * @file sync.h
 * Downloads matches that are not in the database yet.
 */
#pragma once

#include <functional>
#include <string>

#include "config.h"
#include "database.h"
#include "riot_api.h"

struct SyncResult {
    int added = 0;    ///< new matches saved
    int skipped = 0;  ///< matches whose data could not be understood
};

/** @return the full Riot ID, "Name#TAG". */
std::string riotId(const Config& config);

/**
 * Checks the player's newest `maxMatches` matches and saves the missing ones.
 * Each match is saved as soon as it arrives, so if a sync is interrupted the
 * next one carries on from there.
 * @param progress called with (matches done, matches to download)
 */
SyncResult syncMatches(RiotApi& api, Database& db, const Config& config, int maxMatches,
                       const std::function<void(int, int)>& progress = {});
