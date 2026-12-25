/**
 * @file models.h
 * Plain data types describing one finished TFT match.
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

/** One champion on a player's final board. */
struct Unit {
    std::string id;                  ///< Riot's name, e.g. "TFT13_Jinx"
    int stars = 1;                   ///< star level (Riot calls this "tier")
    std::vector<std::string> items;  ///< e.g. "TFT_Item_InfinityEdge"
    int rarity = -1;                 ///< Riot's cost code, or -1 if unknown
};

/** One trait on a player's final board. */
struct Trait {
    std::string id;
    int numUnits = 0;
    int style = 0;  ///< 0 = inactive, then bronze, silver, ... upwards
    int tierTotal = 0;  ///< number of tiers the trait has, or 0 if unknown
};

/** The result of one player in one match. */
struct Participant {
    std::string puuid;
    std::string name;           ///< "Name#TAG", or empty if Riot did not send it
    int placement = 0;          ///< 1 (first) to 8 (last)
    int level = 0;
    int goldLeft = 0;           ///< gold left after the player was eliminated
    int playersEliminated = 0;  ///< number of players this player knocked out
    int lastRound = 0;          ///< rounds are counted from 1, so stage 2-1 is 5
    double timeEliminated = 0;  ///< seconds before the player was eliminated
    int totalDamage = 0;        ///< total damage dealt to other players
    std::vector<Unit> units;
    std::vector<Trait> traits;
};

/** One match together with every player in it. */
struct Match {
    std::string id;
    std::int64_t playedAt = 0;  ///< Unix time in milliseconds
    double gameLength = 0;      ///< seconds
    int queueId = 0;            ///< game mode, e.g. 1100 = ranked
    int setNumber = 0;          ///< TFT set the match was played in
    std::vector<Participant> participants;

    /** @return the player with this puuid, or nullptr if they did not play. */
    const Participant* find(const std::string& puuid) const {
        for (const Participant& p : participants)
            if (p.puuid == puuid) return &p;
        return nullptr;
    }
};
