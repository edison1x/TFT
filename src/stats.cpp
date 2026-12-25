#include "stats.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace {

/** @return the 0.975 quantile of Student's t distribution. */
double tQuantile(int degreesOfFreedom) {
    static const double table[] = {
        12.706, 4.303, 3.182, 2.776, 2.571, 2.447, 2.365, 2.306, 2.262, 2.228,
        2.201,  2.179, 2.160, 2.145, 2.131, 2.120, 2.110, 2.101, 2.093, 2.086,
        2.080,  2.074, 2.069, 2.064, 2.060, 2.056, 2.052, 2.048, 2.045, 2.042};
    if (degreesOfFreedom <= 30) return table[degreesOfFreedom - 1];
    // First correction term to the normal quantile z: z + (z³ + z) / (4·df).
    // Accurate to about 0.003 or better for df > 30.
    const double z = 1.96;
    return z + (z * z * z + z) / (4.0 * degreesOfFreedom);
}

/** @return the distinct ids on a board. */
std::set<std::string> idsOnBoard(const Participant& player, GroupBy groupBy) {
    std::set<std::string> ids;
    if (groupBy == GroupBy::Trait) {
        for (const Trait& t : player.traits)
            if (t.style > 0) ids.insert(t.id);  // active traits only
        return ids;
    }
    for (const Unit& u : player.units) {
        if (groupBy == GroupBy::Unit) ids.insert(u.id);
        else ids.insert(u.items.begin(), u.items.end());
    }
    return ids;
}

}  // namespace

Estimate meanInterval(const std::vector<double>& values) {
    Estimate e;
    e.n = static_cast<int>(values.size());
    if (e.n == 0) return e;
    double sum = 0;
    for (double v : values) sum += v;
    e.mean = e.low = e.high = sum / e.n;
    if (e.n < 2) return e;

    double squares = 0;
    for (double v : values) squares += (v - e.mean) * (v - e.mean);
    const double standardError = std::sqrt(squares / (e.n - 1) / e.n);
    const double margin = tQuantile(e.n - 1) * standardError;
    e.low = e.mean - margin;
    e.high = e.mean + margin;
    e.hasInterval = true;
    return e;
}

Estimate proportionInterval(int successes, int n) {
    Estimate e;
    e.n = n;
    if (n == 0) return e;
    const double z = 1.96;
    const double p = static_cast<double>(successes) / n;
    const double scale = 1 + z * z / n;
    const double centre = (p + z * z / (2 * n)) / scale;
    const double margin = z / scale * std::sqrt(p * (1 - p) / n + z * z / (4.0 * n * n));
    e.mean = p;
    // The clamp only removes rounding error, such as -1e-17.
    e.low = std::max(0.0, centre - margin);
    e.high = std::min(1.0, centre + margin);
    e.hasInterval = true;
    return e;
}

double shrunkMean(double sum, int n, double priorMean, double k) {
    return (k * priorMean + sum) / (k + n);
}

std::vector<Match> applyFilter(const std::vector<Match>& matches, const Filter& filter) {
    std::vector<Match> kept;
    for (const Match& m : matches)
        if ((filter.queueId == 0 || m.queueId == filter.queueId) &&
            (filter.setNumber == 0 || m.setNumber == filter.setNumber))
            kept.push_back(m);
    const std::size_t last = static_cast<std::size_t>(std::max(0, filter.last));
    if (last > 0 && kept.size() > last)
        kept.erase(kept.begin(), kept.end() - static_cast<std::ptrdiff_t>(last));
    return kept;
}

Overview computeOverview(const std::vector<Match>& matches, const std::string& puuid) {
    Overview result;
    std::vector<double> placements;
    int top4 = 0, wins = 0;
    for (const Match& m : matches) {
        const Participant* me = m.find(puuid);
        if (!me) continue;
        placements.push_back(me->placement);
        if (me->placement <= 4) ++top4;
        if (me->placement == 1) ++wins;
        if (me->placement >= 1 && me->placement <= 8) ++result.placementCounts[me->placement - 1];
    }
    const int n = static_cast<int>(placements.size());
    result.placement = meanInterval(placements);
    // A placement is always between 1 and 8, so cut off impossible values.
    result.placement.low = std::max(result.placement.low, 1.0);
    result.placement.high = std::min(result.placement.high, 8.0);
    result.top4Rate = proportionInterval(top4, n);
    result.winRate = proportionInterval(wins, n);
    return result;
}

std::vector<GroupStats> computeGroups(const std::vector<Match>& matches,
                                      const std::string& puuid, GroupBy groupBy) {
    struct Tally {
        int games = 0, placementSum = 0, top4 = 0;
        int opponentBoards = 0, opponentSum = 0;
    };
    std::map<std::string, Tally> tallies;
    for (const Match& m : matches) {
        if (!m.find(puuid)) continue;
        for (const Participant& p : m.participants) {
            for (const std::string& id : idsOnBoard(p, groupBy)) {
                Tally& t = tallies[id];
                if (p.puuid == puuid) {
                    ++t.games;
                    t.placementSum += p.placement;
                    if (p.placement <= 4) ++t.top4;
                } else {
                    ++t.opponentBoards;
                    t.opponentSum += p.placement;
                }
            }
        }
    }

    const double overall = computeOverview(matches, puuid).placement.mean;
    std::vector<GroupStats> groups;
    for (const auto& [id, t] : tallies) {
        if (t.games == 0) continue;  // only opponents used it
        GroupStats g;
        g.id = id;
        g.games = t.games;
        g.avgPlacement = static_cast<double>(t.placementSum) / t.games;
        g.adjustedPlacement = shrunkMean(t.placementSum, t.games, overall);
        g.top4Rate = static_cast<double>(t.top4) / t.games;
        g.opponentBoards = t.opponentBoards;
        if (t.opponentBoards > 0)
            g.opponentPlacement = static_cast<double>(t.opponentSum) / t.opponentBoards;
        groups.push_back(g);
    }
    // Stable, so equally played entries stay in alphabetical order.
    std::stable_sort(groups.begin(), groups.end(),
                     [](const GroupStats& a, const GroupStats& b) { return a.games > b.games; });
    return groups;
}

std::vector<LobbyComparison> compareWithLobby(const std::vector<Match>& matches,
                                              const std::string& puuid) {
    using Getter = double (*)(const Participant&);
    const std::pair<const char*, Getter> metrics[] = {
        {"Final level", [](const Participant& p) { return double(p.level); }},
        {"Gold left", [](const Participant& p) { return double(p.goldLeft); }},
        {"Damage to players", [](const Participant& p) { return double(p.totalDamage); }},
        {"Players eliminated", [](const Participant& p) { return double(p.playersEliminated); }},
        {"Rounds played", [](const Participant& p) { return double(p.lastRound); }},
    };
    std::vector<LobbyComparison> result;
    for (const auto& [name, get] : metrics) {
        // Pairing each value with its own lobby removes match-to-match variation
        // that affects everybody, such as unusually long games.
        std::vector<double> mine, lobby, differences;
        for (const Match& m : matches) {
            const Participant* me = m.find(puuid);
            if (!me || m.participants.size() < 2) continue;
            double sum = 0;
            for (const Participant& p : m.participants)
                if (&p != me) sum += get(p);
            const double average = sum / static_cast<double>(m.participants.size() - 1);
            mine.push_back(get(*me));
            lobby.push_back(average);
            differences.push_back(get(*me) - average);
        }
        result.push_back({name, meanInterval(mine).mean, meanInterval(lobby).mean,
                          meanInterval(differences)});
    }
    return result;
}

std::string roundName(int lastRound) {
    // Stage 1 has 4 rounds and every later stage has 7.
    if (lastRound <= 4) return "1-" + std::to_string(std::max(lastRound, 1));
    const int afterStage1 = lastRound - 5;
    return std::to_string(2 + afterStage1 / 7) + "-" + std::to_string(1 + afterStage1 % 7);
}
