#include "set_info.h"

#include <algorithm>
#include <map>
#include <set>

namespace {

enum class Status { Impossible, Possible, Known };

/** Converts Riot's rarity number to a gold cost; 0 if it is not a normal one. */
int costFromRarity(int rarity) {
    switch (rarity) {
        case 0: return 1;
        case 1: return 2;
        case 2: return 3;
        case 4: return 4;
        case 6: return 5;
        default: return 0;
    }
}

/** A board reduced to what the deduction needs. */
struct Board {
    std::vector<int> champions;     ///< distinct champion indices
    std::map<int, int> traitCount;  ///< trait index -> number of units
    bool hasEmblem = false;
};

}  // namespace

SetInfo deduceSet(const std::vector<Match>& matches, int setNumber) {
    SetInfo info;
    info.setNumber = setNumber;
    std::map<std::string, int> championIndex, traitIndex;
    std::vector<int> mostUnits, mostTiers;  // per trait
    std::vector<Board> boards;

    // Collect the boards, numbering champions and traits as they appear.
    for (const Match& m : matches) {
        if (m.setNumber != setNumber) continue;
        for (const Participant& p : m.participants) {
            if (p.units.empty()) continue;
            Board board;
            for (const Trait& t : p.traits) {
                const auto [it, isNew] = traitIndex.emplace(t.id, static_cast<int>(info.traits.size()));
                if (isNew) {
                    info.traits.push_back({t.id, 0, false});
                    mostUnits.push_back(0);
                    mostTiers.push_back(0);
                }
                const int i = it->second;
                board.traitCount[i] = t.numUnits;
                TraitInfo& trait = info.traits[i];
                if (t.style > 0 && (trait.activation == 0 || t.numUnits < trait.activation))
                    trait.activation = t.numUnits;
                mostUnits[i] = std::max(mostUnits[i], t.numUnits);
                mostTiers[i] = std::max(mostTiers[i], t.tierTotal);
            }
            std::set<int> distinct;
            for (const Unit& u : p.units) {
                const auto [it, isNew] = championIndex.emplace(u.id, static_cast<int>(info.champions.size()));
                if (isNew) info.champions.push_back({u.id, 0, {}, 0, false});
                distinct.insert(it->second);
                ChampionInfo& champion = info.champions[it->second];
                champion.cost = std::max(champion.cost, costFromRarity(u.rarity));
                for (const std::string& item : u.items)
                    if (item.find("Emblem") != std::string::npos) board.hasEmblem = true;
            }
            board.champions.assign(distinct.begin(), distinct.end());
            boards.push_back(board);
        }
    }
    info.boards = static_cast<int>(boards.size());
    for (std::size_t i = 0; i < info.traits.size(); ++i)
        // One unit activates it and there is nothing further to reach.
        info.traits[i].unique = info.traits[i].activation == 1 && mostUnits[i] == 1 && mostTiers[i] <= 1;

    // Rule 1: intersect the trait lists.
    std::vector<std::vector<Status>> status(
        info.champions.size(), std::vector<Status>(info.traits.size(), Status::Possible));
    for (const Board& b : boards)
        for (int c : b.champions) {
            ++info.champions[c].boards;
            for (std::size_t t = 0; t < info.traits.size(); ++t)
                if (!b.traitCount.count(static_cast<int>(t))) status[c][t] = Status::Impossible;
        }

    // Rules 2 and 3. Every change settles one pair for good, so this must end.
    bool changed = true;
    while (changed) {
        changed = false;
        for (const Board& b : boards)
            for (const auto& [t, count] : b.traitCount) {
                int known = 0, possible = 0;
                for (int c : b.champions) {
                    if (status[c][t] == Status::Known) ++known;
                    if (status[c][t] == Status::Possible) ++possible;
                }
                if (possible == 0) continue;
                Status decided;
                if (known == count) decided = Status::Impossible;
                else if (!b.hasEmblem && known + possible == count) decided = Status::Known;
                else continue;
                for (int c : b.champions)
                    if (status[c][t] == Status::Possible) status[c][t] = decided;
                changed = true;
            }
    }

    std::vector<ChampionInfo> withTraits;
    for (std::size_t c = 0; c < info.champions.size(); ++c) {
        ChampionInfo champion = info.champions[c];
        champion.certain = true;
        for (std::size_t t = 0; t < info.traits.size(); ++t) {
            if (status[c][t] == Status::Impossible) continue;
            champion.traits.push_back(static_cast<int>(t));
            if (status[c][t] == Status::Possible) champion.certain = false;
        }
        if (!champion.traits.empty()) withTraits.push_back(champion);
    }
    info.champions = withTraits;
    return info;
}
