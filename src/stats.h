/**
 * @file stats.h
 * Statistics for one player. These are pure functions: no network, no database.
 */
#pragma once

#include <array>
#include <string>
#include <vector>

#include "models.h"

/** An estimated mean with a 95% confidence interval. */
struct Estimate {
    int n = 0;
    double mean = 0;
    double low = 0;
    double high = 0;
    bool hasInterval = false;  ///< false when there is too little data for one
};

/** Which matches to include. Zero means "no restriction". */
struct Filter {
    int queueId = 0;
    int setNumber = 0;
    int last = 0;  ///< only the most recent `last` matches, after the other filters
};

struct Overview {
    Estimate placement;
    Estimate top4Rate;
    Estimate winRate;
    std::array<int, 8> placementCounts{};  ///< [0] = number of 1st places, and so on
};

/** Results of boards that contain one particular unit, item or trait. */
struct GroupStats {
    std::string id;
    int games = 0;
    double avgPlacement = 0;
    double adjustedPlacement = 0;  ///< see shrunkMean()
    double top4Rate = 0;
    int opponentBoards = 0;        ///< opponents' boards that contained it
    double opponentPlacement = 0;  ///< their average placement
};

/** The player compared with the 7 opponents in the same lobby. */
struct LobbyComparison {
    std::string metric;
    double mine = 0;
    double lobby = 0;
    Estimate difference;  ///< mean of (mine - lobby average) over matches
};

enum class GroupBy { Unit, Item, Trait };

/**
 * Student-t interval for a mean: x̄ ± t · s / √n, where s² has divisor n - 1.
 * Assumes the values are independent, identically distributed and either
 * roughly normal or numerous. No interval is given if n < 2.
 */
Estimate meanInterval(const std::vector<double>& values);

/**
 * Wilson score interval for a proportion. Unlike p̂ ± 1.96·√(p̂(1-p̂)/n), it stays
 * within [0, 1] and remains sensible for small n or p̂ near 0 or 1.
 */
Estimate proportionInterval(int successes, int n);

/**
 * Pulls the mean of a small sample towards a prior mean:
 *     (k · priorMean + sum) / (k + n)
 * This acts as though we had already seen k games at the prior mean. As n grows
 * the result tends to the sample mean. We choose k = 10 as a judgement call.
 */
double shrunkMean(double sum, int n, double priorMean, double k = 10.0);

/** Applies a filter. `matches` must be sorted oldest first. */
std::vector<Match> applyFilter(const std::vector<Match>& matches, const Filter& filter);

Overview computeOverview(const std::vector<Match>& matches, const std::string& puuid);

/**
 * Average placement for each unit, item or active trait the player used, most
 * played first. A board counts once per id even if it holds duplicates.
 */
std::vector<GroupStats> computeGroups(const std::vector<Match>& matches,
                                      const std::string& puuid, GroupBy groupBy);

std::vector<LobbyComparison> compareWithLobby(const std::vector<Match>& matches,
                                              const std::string& puuid);

/** Converts a round count to the in-game name, e.g. 5 -> "2-1". */
std::string roundName(int lastRound);
