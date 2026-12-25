/**
 * @file comps.h
 * Groups similar final boards into "comps" (team compositions).
 *
 * Similarity. Treat a board as its set of distinct champions. For boards A, B
 * we use the Jaccard similarity |A ∩ B| / |A ∪ B|, which is 1 for identical
 * sets and 0 for disjoint ones. The similarity of two groups of boards is the
 * mean similarity over all pairs with one board from each ("average linkage").
 *
 * Clustering. Start with every board in a group of its own and repeatedly merge
 * the most similar groups, until no two groups have similarity >= kThreshold.
 */
#pragma once

#include <string>
#include <vector>

#include "models.h"
#include "stats.h"

/**
 * Two 8-champion boards sharing 5 have similarity 5/11 = 0.45; sharing 4 gives
 * 4/12 = 0.33. So 0.4 roughly means "more than half in common". This is a
 * judgement call: a higher value gives more, tighter groups.
 */
constexpr double kThreshold = 0.4;

/** A set of distinct champions, stored as sorted integer codes. */
using Board = std::vector<int>;

/** A group of the player's boards, with their results. */
struct Comp {
    std::string trait;               ///< most common leading trait, "" if none
    std::string carry;               ///< champion given the most items, "" if none
    std::vector<std::string> core;   ///< champions on at least 60% of the boards
    std::vector<std::string> matchIds;
    GroupStats stats;                ///< stats.id is unused
};

/** @return |A ∩ B| / |A ∪ B|, or 0 if both boards are empty. */
double jaccard(const Board& a, const Board& b);

/**
 * Average-linkage clustering in O(n²) time and memory.
 * @return groups of indices into `boards`, each group in increasing order
 */
std::vector<std::vector<int>> clusterBoards(const std::vector<Board>& boards,
                                            double threshold = kThreshold);

/**
 * Groups the player's boards, most played first. Each opponent board from the
 * same matches is then assigned to its most similar comp, if the similarity is
 * at least kThreshold. Empty boards are ignored.
 */
std::vector<Comp> computeComps(const std::vector<Match>& matches, const std::string& puuid);
