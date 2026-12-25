#include "demo.h"

#include <algorithm>
#include <random>
#include <string>
#include <vector>

const char* const kDemoPuuid = "demo-player-0";

namespace {

struct DemoUnit { const char* name; const char* trait; };
const DemoUnit kUnits[] = {
    {"Jinx", "Sniper"}, {"Caitlyn", "Sniper"}, {"Ashe", "Sniper"}, {"Ezreal", "Sniper"},
    {"Ahri", "Sorcerer"}, {"Lux", "Sorcerer"}, {"Annie", "Sorcerer"}, {"Veigar", "Sorcerer"},
    {"Garen", "Bastion"}, {"Leona", "Bastion"}, {"Poppy", "Bastion"}, {"Braum", "Bastion"},
    {"Yasuo", "Duelist"}, {"Fiora", "Duelist"}, {"Irelia", "Duelist"}, {"LeeSin", "Duelist"},
};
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
            std::vector<int> order;
            for (int u = 0; u < 16; ++u) order.push_back(u);
            for (int u = 15; u > 0; --u) std::swap(order[u], order[below(u + 1)]);
            std::stable_partition(order.begin(), order.end(), [main](int u) { return u / 4 == main; });
            int perTrait[4] = {0, 0, 0, 0};
            for (int k = 0; k < p.level; ++k) {
                const int u = order[k];
                ++perTrait[u / 4];
                Unit unit{std::string("DEMO_") + kUnits[u].name, 1 + below(3), {}};
                for (int slot = k < 2 ? 3 : below(2); slot > 0; --slot)
                    unit.items.push_back(std::string("DEMO_Item_") + kItems[below(8)]);
                p.units.push_back(unit);
            }
            for (int t = 0; t < 4; ++t)
                if (perTrait[t] > 0)
                    p.traits.push_back({std::string("DEMO_") + kUnits[t * 4].trait, perTrait[t],
                                        perTrait[t] / 2});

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
