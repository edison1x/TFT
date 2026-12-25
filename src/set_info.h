/**
 * @file set_info.h
 * Works out a set's champions and traits from stored matches.
 *
 * Riot's match data does not say which traits a champion has, but every board
 * lists its champions and how many units count towards each trait. With enough
 * boards the traits can be deduced, so no other data source is needed.
 */
#pragma once

#include <string>
#include <vector>

#include "models.h"

struct TraitInfo {
    std::string id;
    /**
     * Fewest units seen activating the trait, or 0 if never seen active. The
     * true number may be smaller if that case has not been seen yet.
     */
    int activation = 0;
    bool unique = false;  ///< belongs to one champion and is always active
};

struct ChampionInfo {
    std::string id;
    int cost = 0;             ///< gold cost, or 0 if unknown
    std::vector<int> traits;  ///< indices into SetInfo::traits
    int boards = 0;           ///< number of boards it was seen on
    bool certain = false;     ///< every trait was confirmed by some board
};

struct SetInfo {
    int setNumber = 0;
    int boards = 0;  ///< number of boards used
    std::vector<TraitInfo> traits;
    std::vector<ChampionInfo> champions;
};

/**
 * Deduces a set's champions and traits. Units without any trait, such as
 * summoned units, are left out.
 *
 * Assumption: a champion counts once towards each of its traits, and a trait's
 * count is at least the number of distinct champions with that trait on the
 * board. (Emblems can make it larger.) Then:
 *
 *  1. A champion's traits lie in the intersection of the trait lists of all
 *     boards it appears on. These are the "possible" pairs.
 *  2. If a board without emblems shows trait t with count k, and exactly k
 *     champions on it can possibly have t, then all k of them do.
 *  3. If k champions on a board are known to have t and the count is k, no
 *     other champion on that board has t.
 *
 * Rules 2 and 3 are repeated until nothing changes. Pairs still undecided are
 * kept as traits, and the champion is marked as not certain.
 */
SetInfo deduceSet(const std::vector<Match>& matches, int setNumber);
