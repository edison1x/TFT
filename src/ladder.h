/**
 * @file ladder.h
 * Finds boards with as many active traits as possible, for augments such as
 * Trait Ladder that reward the number of non-unique active traits.
 *
 * The problem. Choose a set B of at most k champions. For a trait t let
 *     natural(t) = number of champions in B with t,
 *     count(t)   = natural(t) + min(emblems of t, |B| - natural(t)),
 * because an emblem must go on a champion without that trait. Maximise the
 * number of non-unique traits with count(t) >= activation(t). Among the boards
 * that achieve the maximum, prefer the lowest total cost.
 *
 * Method. A quick local search finds a good board. Branch and bound then tries
 * to prove that nothing better exists. If time runs out, the best board so far
 * is returned and marked as not proven.
 */
#pragma once

#include <chrono>
#include <vector>

#include "set_info.h"

/**
 * With at most 3 emblems in total any holder has room for all of them, since a
 * champion carries 3 items. So the emblem rule above is exact.
 */
constexpr int kMaxEmblems = 3;

struct LadderQuery {
    int maxChampions = 8;
    int maxCost = 5;                ///< ignore champions that cost more
    std::vector<int> mustInclude;   ///< champion indices (exempt from maxCost)
    std::vector<int> emblems;       ///< trait indices, repeated for duplicates
};

struct LadderBoard {
    int size = 0;                   ///< the limit k this board was found for
    std::vector<int> champions;     ///< may be fewer than k if more do not help
    std::vector<int> activeTraits;  ///< the non-unique active traits
    int cost = 0;                   ///< total gold for one copy of each champion
    bool traitsProven = false;      ///< no board has more active traits
    bool costProven = false;        ///< and none that ties is cheaper
};

/** @return the non-unique traits active on a board. */
std::vector<int> activeTraits(const SetInfo& set, const std::vector<int>& champions,
                              const std::vector<int>& emblems);

/**
 * Finds the best board for each size limit, from the number of required
 * champions (at least 1) up to maxChampions.
 * @param timeLimit total time to spend, shared between the sizes
 * @throws std::invalid_argument if the query is impossible
 */
std::vector<LadderBoard> solveLadder(const SetInfo& set, const LadderQuery& query,
                                     std::chrono::milliseconds timeLimit);
