#include "sync.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "match_parser.h"

std::string riotId(const Config& config) { return config.riotName + "#" + config.tag; }

SyncResult syncMatches(RiotApi& api, Database& db, const Config& config, int maxMatches,
                       const std::function<void(int, int)>& progress) {
    const std::string puuid = api.fetchPuuid(config.riotName, config.tag);

    // Riot encrypts puuids separately for each registered app, so changing to a
    // different kind of key changes them. Old and new data would not match up.
    const std::string known = db.findPuuid(riotId(config));
    if (!known.empty() && known != puuid)
        throw std::runtime_error("Riot now gives a different id for " + riotId(config) +
            ", probably because the API key belongs to a different app. "
            "Rename or move tft.db, then sync again.");
    db.savePuuid(riotId(config), puuid);

    // Step 1: list the recent matches and keep the ones we do not have.
    std::vector<std::string> missing;
    const int pageSize = 100;
    for (int start = 0; start < maxMatches; start += pageSize) {
        const int count = std::min(pageSize, maxMatches - start);
        const std::vector<std::string> ids = api.fetchMatchIds(puuid, start, count);
        for (const std::string& id : ids)
            if (!db.hasMatch(id)) missing.push_back(id);
        if (static_cast<int>(ids.size()) < count) break;  // no older matches
    }

    // Step 2: download them.
    SyncResult result;
    const int total = static_cast<int>(missing.size());
    for (int i = 0; i < total; ++i) {
        try {
            db.saveMatch(api.fetchMatch(missing[i]));
            ++result.added;
        } catch (const MatchParseError& error) {
            // One odd match should not block all the others.
            std::cerr << "Skipping " << missing[i] << ": " << error.what() << '\n';
            ++result.skipped;
        }
        if (progress) progress(i + 1, total);
    }
    return result;
}
