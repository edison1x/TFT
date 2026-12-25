#include "comps.h"

#include <algorithm>
#include <map>

namespace {

/** Gives each champion name a small integer, as integers compare faster. */
class UnitCodes {
public:
    Board encode(const Participant& player) {
        Board board;
        for (const Unit& u : player.units)
            board.push_back(codes_.emplace(u.id, static_cast<int>(codes_.size())).first->second);
        std::sort(board.begin(), board.end());
        board.erase(std::unique(board.begin(), board.end()), board.end());
        return board;
    }

private:
    std::map<std::string, int> codes_;
};

/** @return the key with the largest count (first alphabetically if tied), or "". */
std::string mostCommon(const std::map<std::string, int>& counts) {
    std::string best;
    int bestCount = 0;
    for (const auto& [key, count] : counts)
        if (count > bestCount) {
            best = key;
            bestCount = count;
        }
    return best;
}

/** Fills in the names that describe a comp, given its boards. */
void describe(Comp& comp, const std::vector<const Participant*>& boards) {
    std::map<std::string, int> leading, items, appearances;
    for (const Participant* p : boards) {
        // A board's leading trait is its highest tier one, then the largest.
        const Trait* lead = nullptr;
        for (const Trait& t : p->traits)
            if (t.style > 0 && (!lead || t.style > lead->style ||
                                (t.style == lead->style && t.numUnits > lead->numUnits)))
                lead = &t;
        if (lead) ++leading[lead->id];

        std::map<std::string, int> onBoard;  // distinct champions -> items held
        for (const Unit& u : p->units) onBoard[u.id] += static_cast<int>(u.items.size());
        for (const auto& [id, itemCount] : onBoard) {
            ++appearances[id];
            items[id] += itemCount;
        }
    }
    comp.trait = mostCommon(leading);
    comp.carry = mostCommon(items);

    for (const auto& [id, count] : appearances)
        if (10 * count >= 6 * static_cast<int>(boards.size())) comp.core.push_back(id);
    std::stable_sort(comp.core.begin(), comp.core.end(), [&](const auto& a, const auto& b) {
        return appearances[a] > appearances[b];
    });
}

}  // namespace

double jaccard(const Board& a, const Board& b) {
    std::size_t i = 0, j = 0, shared = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i] == b[j]) { ++shared; ++i; ++j; }
        else if (a[i] < b[j]) ++i;
        else ++j;
    }
    const std::size_t either = a.size() + b.size() - shared;
    return either == 0 ? 0.0 : static_cast<double>(shared) / static_cast<double>(either);
}

/*
 * This uses the "nearest-neighbour chain" method. Start from any group and keep
 * stepping to the most similar other group. Similarity rises along the chain,
 * so it must reach two groups that are each other's nearest neighbour.
 *
 * If their similarity is >= threshold, merge them. Average linkage satisfies
 *     s(A ∪ B, C) <= max(s(A, C), s(B, C)),
 * so merging never brings another group closer. Hence:
 *   - merging mutual neighbours as we find them gives the same groups as always
 *     merging the most similar pair overall (apart from how ties are broken);
 *   - if their similarity is < threshold, neither can ever merge again, so both
 *     are finished.
 *
 * Every step of the chain costs O(n) and there are O(n) steps, giving O(n²).
 */
std::vector<std::vector<int>> clusterBoards(const std::vector<Board>& boards, double threshold) {
    const std::size_t n = boards.size();
    std::vector<std::vector<int>> members(n), finished;
    std::vector<double> similarity(n * n);  // row a, column b: s(a, b)
    std::vector<std::size_t> active(n);     // groups that may still merge
    for (std::size_t a = 0; a < n; ++a) {
        members[a] = {static_cast<int>(a)};
        active[a] = a;
        for (std::size_t b = 0; b < a; ++b)
            similarity[a * n + b] = similarity[b * n + a] = jaccard(boards[a], boards[b]);
    }
    auto deactivate = [&](std::size_t g) {
        active.erase(std::find(active.begin(), active.end(), g));
    };
    auto finish = [&](std::size_t g) {
        std::sort(members[g].begin(), members[g].end());
        finished.push_back(members[g]);
        deactivate(g);
    };

    std::vector<std::size_t> chain;
    while (active.size() > 1) {
        if (chain.empty()) chain.push_back(active.front());
        const std::size_t top = chain.back();

        // Ties favour the previous group, which guarantees the chain ends.
        const bool hasPrevious = chain.size() > 1;
        std::size_t nearest = hasPrevious ? chain[chain.size() - 2] : top;
        double best = hasPrevious ? similarity[top * n + nearest] : -1.0;
        for (std::size_t g : active)
            if (g != top && similarity[top * n + g] > best) {
                nearest = g;
                best = similarity[top * n + g];
            }
        if (!hasPrevious || nearest != chain[chain.size() - 2]) {
            chain.push_back(nearest);
            continue;
        }

        // `top` and `nearest` are each other's nearest neighbour.
        chain.resize(chain.size() - 2);
        if (best < threshold) {
            finish(top);
            finish(nearest);
            continue;
        }
        // Merge `nearest` into `top`; the new mean is weighted by group size.
        const double wTop = static_cast<double>(members[top].size());
        const double wNear = static_cast<double>(members[nearest].size());
        for (std::size_t g : active) {
            if (g == top || g == nearest) continue;
            const double merged = (wTop * similarity[top * n + g] + wNear * similarity[nearest * n + g]) /
                                  (wTop + wNear);
            similarity[top * n + g] = similarity[g * n + top] = merged;
        }
        members[top].insert(members[top].end(), members[nearest].begin(), members[nearest].end());
        deactivate(nearest);
    }
    if (!active.empty()) finish(active.front());
    std::sort(finished.begin(), finished.end());  // a fixed order, whatever the merge order
    return finished;
}

std::vector<Comp> computeComps(const std::vector<Match>& matches, const std::string& puuid) {
    UnitCodes codes;
    std::vector<Board> mine;
    std::vector<const Participant*> players;  // players[i] and played[i] belong to mine[i]
    std::vector<const Match*> played;
    for (const Match& m : matches) {
        const Participant* me = m.find(puuid);
        if (!me || me->units.empty()) continue;
        mine.push_back(codes.encode(*me));
        players.push_back(me);
        played.push_back(&m);
    }

    const double overall = computeOverview(matches, puuid).placement.mean;
    const std::vector<std::vector<int>> groups = clusterBoards(mine);
    std::vector<int> groupOf(mine.size());
    std::vector<Comp> comps;
    for (std::size_t g = 0; g < groups.size(); ++g) {
        Comp comp;
        std::vector<const Participant*> boards;
        int sum = 0, top4 = 0;
        for (int i : groups[g]) {
            groupOf[i] = static_cast<int>(g);
            boards.push_back(players[i]);
            comp.matchIds.push_back(played[i]->id);
            sum += players[i]->placement;
            if (players[i]->placement <= 4) ++top4;
        }
        describe(comp, boards);
        const int games = static_cast<int>(boards.size());
        comp.stats.games = games;
        comp.stats.avgPlacement = static_cast<double>(sum) / games;
        comp.stats.adjustedPlacement = shrunkMean(sum, games, overall);
        comp.stats.top4Rate = static_cast<double>(top4) / games;
        comps.push_back(comp);
    }

    // Assign opponents' boards. The groups themselves do not change.
    std::vector<int> opponentSum(comps.size(), 0);
    for (const Match* m : played) {
        for (const Participant& p : m->participants) {
            if (p.puuid == puuid || p.units.empty()) continue;
            const Board board = codes.encode(p);
            std::vector<double> total(comps.size(), 0.0);
            for (std::size_t i = 0; i < mine.size(); ++i) total[groupOf[i]] += jaccard(board, mine[i]);
            std::size_t nearest = 0;
            double best = -1;
            for (std::size_t g = 0; g < comps.size(); ++g) {
                const double mean = total[g] / comps[g].stats.games;
                if (mean > best) { best = mean; nearest = g; }
            }
            if (best < kThreshold) continue;
            ++comps[nearest].stats.opponentBoards;
            opponentSum[nearest] += p.placement;
        }
    }
    for (std::size_t g = 0; g < comps.size(); ++g)
        if (comps[g].stats.opponentBoards > 0)
            comps[g].stats.opponentPlacement =
                static_cast<double>(opponentSum[g]) / comps[g].stats.opponentBoards;

    std::stable_sort(comps.begin(), comps.end(),
                     [](const Comp& a, const Comp& b) { return a.stats.games > b.stats.games; });
    return comps;
}
