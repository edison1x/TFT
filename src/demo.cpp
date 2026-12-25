#include "demo.h"

#include <algorithm>
#include <map>
#include <random>
#include <string>
#include <vector>

const char* const kDemoPuuid = "demo-player-0";

namespace {

// A made-up set: real champion names, but invented costs and traits.
struct DemoUnit { const char* name; int cost; std::vector<const char*> traits; };
const std::vector<DemoUnit> kUnits = {
    {"Jinx", 4, {"Sniper", "Rebel"}},      {"Caitlyn", 1, {"Sniper", "Enforcer"}},
    {"Ashe", 2, {"Sniper", "Frost"}},      {"Ezreal", 3, {"Sniper", "Scholar"}},
    {"Senna", 5, {"Sniper", "Shadow"}},    {"Ahri", 4, {"Sorcerer", "Spirit"}},
    {"Lux", 2, {"Sorcerer", "Scholar"}},   {"Annie", 1, {"Sorcerer", "Shadow"}},
    {"Veigar", 3, {"Sorcerer", "Yordle"}}, {"Zoe", 5, {"Sorcerer", "Rebel", "Scholar"}},
    {"Garen", 1, {"Bastion", "Royal"}},    {"Leona", 3, {"Bastion", "Rebel"}},
    {"Poppy", 2, {"Bastion", "Yordle"}},   {"Braum", 4, {"Bastion", "Frost"}},
    {"Taric", 5, {"Bastion", "Spirit", "Royal"}}, {"Yasuo", 4, {"Duelist", "Spirit"}},
    {"Fiora", 2, {"Duelist", "Royal"}},    {"Irelia", 3, {"Duelist", "Enforcer"}},
    {"Vi", 1, {"Duelist", "Enforcer"}},    {"Gwen", 5, {"Duelist", "Shadow", "Tailor"}},
};
const int kUnitsPerMainTrait = 5;  // Sniper, Sorcerer, Bastion, then Duelist
const char* const kItems[] = {"InfinityEdge", "GuinsoosRageblade", "BlueBuff", "WarmogsArmor",
                              "BrambleVest", "Bloodthirster", "JeweledGauntlet", "LastWhisper"};

}  // namespace

void addDemoMatches(Database& db, int count) {
    // A fixed seed gives the same data every time. We use rng() % n because the
    // standard distributions may differ between compilers.
    std::mt19937 rng(2024);
    auto below = [&rng](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };

    for (int i = 0; i < count; ++i) {
        Match match;
        match.id = "DEMO_" + std::to_string(1000 + i);
        match.playedAt = 1760000000000LL + i * 9 * 3600 * 1000LL;
        match.gameLength = 1800 + below(600);
        match.queueId = below(4) == 0 ? 1090 : 1100;
        match.setNumber = i < count / 3 ? 14 : 15;

        // Each player gets a random board and a strength; strength sets placement.
        std::vector<std::pair<double, Participant>> players;
        for (int seat = 0; seat < 8; ++seat) {
            Participant p;
            p.puuid = "demo-player-" + std::to_string(seat);
            p.name = seat == 0 ? "Demo#EUW" : "Opponent" + std::to_string(seat) + "#EUW";
            p.level = 7 + below(3);
            p.goldLeft = below(40);

            // Prefer units from one "main" trait, so that boards look like comps.
            const int main = below(4);
            const int count = static_cast<int>(kUnits.size());
            std::vector<int> order;
            for (int u = 0; u < count; ++u) order.push_back(u);
            for (int u = count - 1; u > 0; --u) std::swap(order[u], order[below(u + 1)]);
            std::stable_partition(order.begin(), order.end(),
                                  [main](int u) { return u / kUnitsPerMainTrait == main; });
            std::map<std::string, int> traitCount;
            for (int k = 0; k < p.level; ++k) {
                const DemoUnit& champion = kUnits[order[k]];
                for (const char* trait : champion.traits) ++traitCount[trait];
                static const int rarity[] = {0, 1, 2, 4, 6};  // Riot's codes for 1 to 5 gold
                Unit unit{std::string("DEMO_") + champion.name, 1 + below(3), {}, rarity[champion.cost - 1]};
                for (int slot = k < 2 ? 3 : below(2); slot > 0; --slot)
                    unit.items.push_back(std::string("DEMO_Item_") + kItems[below(8)]);
                p.units.push_back(unit);
            }
            for (const auto& [trait, units] : traitCount) {
                // Tailor belongs to one champion. The rest activate at 2 units, then 4.
                const bool unique = trait == "Tailor";
                p.traits.push_back({"DEMO_" + trait, units, unique ? 1 : std::min(units / 2, 2), unique ? 1 : 2});
            }

            const double strength = p.level * 4 + below(20) + (seat == 0 ? 3 : 0) + (main == 0 ? 3 : 0);
            players.push_back({strength, p});
        }
        std::stable_sort(players.begin(), players.end(),
                         [](const auto& a, const auto& b) { return a.first > b.first; });
        for (int rank = 0; rank < 8; ++rank) {
            Participant& p = players[rank].second;
            p.placement = rank + 1;
            p.lastRound = 40 - 2 * rank + below(2);
            p.timeEliminated = match.gameLength - rank * 90;
            p.totalDamage = 130 - rank * 13 + below(20);
            p.playersEliminated = rank < 3 ? below(4 - rank) : 0;
            match.participants.push_back(p);
        }
        db.saveMatch(match);
    }
}
