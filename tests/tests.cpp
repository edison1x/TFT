/**
 * @file tests.cpp
 * Unit tests. Expected values were worked out by hand or from standard tables.
 */
#include <cmath>
#include <functional>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <string>

#include "comps.h"
#include "database.h"
#include "demo.h"
#include "ladder.h"
#include "match_parser.h"
#include "rate_limiter.h"
#include "set_info.h"
#include "stats.h"

#include <algorithm>
#include <cstdio>
#include <sqlite3.h>

using namespace std::chrono_literals;

static int failures = 0;

/** Reports a failed condition but carries on, so one run shows every failure. */
#define CHECK(condition)                                                          \
    do {                                                                          \
        if (!(condition)) {                                                       \
            std::cerr << "FAILED line " << __LINE__ << ": " << #condition << '\n'; \
            ++failures;                                                           \
        }                                                                         \
    } while (false)

static bool near(double a, double b, double tolerance = 1e-3) { return std::abs(a - b) < tolerance; }

/** A two-player match in Riot's format. The second player has two of one unit. */
static const char* const kMatchJson = R"({
 "metadata": {"match_id": "EUW1_1"},
 "info": {"game_datetime": 1700000000123, "game_length": 2000.5, "queue_id": 1100,
  "tft_set_number": 15, "participants": [
   {"puuid": "me", "placement": 1, "level": 9, "gold_left": 3, "players_eliminated": 2,
    "last_round": 38, "time_eliminated": 2000.5, "total_damage_to_players": 120,
    "riotIdGameName": "A'; DROP TABLE matches;--", "riotIdTagline": "EUW",
    "units": [{"character_id": "TFT15_Jinx", "tier": 2, "itemNames": ["X", "X", "Y"]},
              {"character_id": "TFT15_Ahri", "tier": 1, "itemNames": []}],
    "traits": [{"name": "Sniper", "num_units": 4, "style": 2},
               {"name": "Mage", "num_units": 1, "style": 0}]},
   {"puuid": "other", "placement": 2, "level": 8, "gold_left": 0, "players_eliminated": 1,
    "last_round": 37, "time_eliminated": 1980, "total_damage_to_players": 90,
    "units": [{"character_id": "TFT15_Jinx", "tier": 1}, {"character_id": "TFT15_Jinx", "tier": 3}],
    "traits": []}]}})";

static void testParser() {
    const Match m = parseMatch(kMatchJson);
    CHECK(m.id == "EUW1_1" && m.playedAt == 1700000000123 && m.setNumber == 15);
    CHECK(m.participants.size() == 2);
    const Participant* me = m.find("me");
    CHECK(me && me->placement == 1 && me->units[0].items.size() == 3);
    CHECK(m.find("nobody") == nullptr);

    for (const char* bad : {"", "[]", "{}", "{\"metadata\":{\"match_id\":5}}"}) {
        bool threw = false;
        try { parseMatch(bad); } catch (const MatchParseError&) { threw = true; }
        CHECK(threw);
    }

    // Several bots may share one id; they must come out distinct.
    std::string bots = kMatchJson;
    bots.replace(bots.find("\"other\""), 7, "\"me\"");
    const Match b = parseMatch(bots);
    CHECK(b.participants[0].puuid == "me" && b.participants[1].puuid == "me-2");
}

static void testDatabase() {
    Database db(":memory:");
    const Match m = parseMatch(kMatchJson);
    CHECK(!db.hasMatch(m.id));
    db.saveMatch(m);
    db.saveMatch(m);  // saving twice must not duplicate anything
    CHECK(db.hasMatch(m.id));

    const auto loaded = db.loadMatches("me");
    CHECK(loaded.size() == 1);
    CHECK(loaded[0].playedAt == m.playedAt && loaded[0].participants.size() == 2);
    const Participant* me = loaded[0].find("me");
    CHECK(me && me->name == "A'; DROP TABLE matches;--#EUW" && me->totalDamage == 120);
    CHECK(me && me->units.size() == 2 && me->units[1].id == "TFT15_Ahri" && me->units[1].items.empty());
    CHECK(me && (me->units[0].items == std::vector<std::string>{"X", "X", "Y"}));
    CHECK(me && me->traits.size() == 2);
    const Participant* other = loaded[0].find("other");
    CHECK(other && other->units.size() == 2 && other->units[1].stars == 3);
    CHECK(db.loadMatches("nobody").empty());

    db.savePuuid("Name#EUW", "abc");
    CHECK(db.findPuuid("name#euw") == "abc");  // Riot IDs ignore case
    CHECK(db.findPuuid("x").empty());
}

static void testIntervals() {
    CHECK(!meanInterval({}).hasInterval && !meanInterval({3}).hasInterval);
    // Values 1..5: mean 3, s² = 2.5, standard error √0.5, t(4) = 2.776.
    const Estimate e = meanInterval({1, 2, 3, 4, 5});
    CHECK(near(e.mean, 3) && near(e.high - 3, 2.776 * std::sqrt(0.5)) && near(3 - e.low, e.high - 3));
    // df = 99: from tables, t = 1.984. With 50 zeros and 50 twos, s = √(100/99).
    std::vector<double> many(100, 0.0);
    for (int i = 0; i < 50; ++i) many[i] = 2;
    CHECK(near(meanInterval(many).high - 1, 1.984 * std::sqrt(100.0 / 99) / 10));
    // Wilson interval for 5 out of 10 is (0.2366, 0.7634).
    const Estimate p = proportionInterval(5, 10);
    CHECK(near(p.low, 0.2366) && near(p.high, 0.7634));
    CHECK(proportionInterval(0, 5).low == 0 && proportionInterval(0, 5).high > 0.3);
    CHECK(!proportionInterval(0, 0).hasInterval);
    CHECK(near(shrunkMean(2, 2, 4.5), (45.0 + 2) / 12));
}

static void testStats() {
    const std::vector<Match> one{parseMatch(kMatchJson)};
    const Overview o = computeOverview(one, "me");
    CHECK(o.placement.n == 1 && o.placementCounts[0] == 1 && near(o.winRate.mean, 1));

    const auto units = computeGroups(one, "me", GroupBy::Unit);
    CHECK(units.size() == 2);
    // The opponent's two Jinxes are on one board, so they count once.
    CHECK(units[1].id == "TFT15_Jinx" && units[1].games == 1 && units[1].opponentBoards == 1);
    CHECK(near(units[1].opponentPlacement, 2));
    CHECK(computeGroups(one, "me", GroupBy::Item)[0].games == 1);   // duplicate item X
    CHECK(computeGroups(one, "me", GroupBy::Trait).size() == 1);    // Mage is inactive
    CHECK(near(compareWithLobby(one, "me")[0].difference.mean, 1)); // level 9 against 8

    CHECK(computeOverview({}, "me").placement.n == 0);
    CHECK(computeGroups({}, "me", GroupBy::Unit).empty());
    CHECK(roundName(1) == "1-1" && roundName(4) == "1-4" && roundName(5) == "2-1");
    CHECK(roundName(11) == "2-7" && roundName(12) == "3-1");
}

/** @return the mean similarity between two groups, straight from the definition. */
static double groupSimilarity(const std::vector<Board>& boards, const std::vector<int>& a,
                              const std::vector<int>& b) {
    double sum = 0;
    for (int i : a)
        for (int j : b) sum += jaccard(boards[i], boards[j]);
    return sum / static_cast<double>(a.size() * b.size());
}

static void testClustering() {
    using Groups = std::vector<std::vector<int>>;
    CHECK(near(jaccard({1, 2, 3}, {2, 3, 4}), 0.5) && jaccard({1}, {2}) == 0 && jaccard({}, {}) == 0);
    CHECK(clusterBoards({}).empty());
    CHECK((clusterBoards({{1}}) == Groups{{0}}));
    CHECK((clusterBoards({{1, 2, 3}, {7, 8, 9}, {1, 2, 4}, {7, 8}}) == Groups{{0, 2}, {1, 3}}));
    CHECK((clusterBoards({{1}, {1}, {1}, {1}}) == Groups{{0, 1, 2, 3}}));  // all tied
    CHECK((clusterBoards({{1}, {2}, {3}}) == Groups{{0}, {1}, {2}}));      // nothing alike
    // s(0,1) = s(1,2) = 1/2 but s(0,2) = 1/5, so {0,1} and 2 have mean 0.35 < 0.4:
    // a chain of similar boards is not enough to join them all.
    CHECK((clusterBoards({{1, 2, 3}, {2, 3, 4}, {3, 4, 5}}).size() == 2));

    // Random boards: the result must be a partition in which no two groups are
    // still similar enough to merge.
    std::mt19937 rng(1);
    for (int trial = 0; trial < 200; ++trial) {
        std::vector<Board> boards;
        for (int i = 0; i < 40; ++i) {
            std::set<int> units;
            while (units.size() < 5) units.insert(static_cast<int>(rng() % 12));
            boards.emplace_back(units.begin(), units.end());
        }
        const Groups groups = clusterBoards(boards);
        std::set<int> seen;
        std::size_t total = 0;
        bool separated = true;
        for (std::size_t a = 0; a < groups.size(); ++a) {
            seen.insert(groups[a].begin(), groups[a].end());
            total += groups[a].size();
            for (std::size_t b = 0; b < a; ++b)
                if (groupSimilarity(boards, groups[a], groups[b]) >= kThreshold + 1e-9) separated = false;
        }
        CHECK(seen.size() == 40 && total == 40);
        CHECK(separated);
    }
}

static void testComps() {
    // Three matches: A twice (placing 1 and 4), then an unrelated board B (8).
    auto unit = [](const char* id, int items) {
        return Unit{id, 1, std::vector<std::string>(static_cast<std::size_t>(items), "I")};
    };
    auto player = [](const char* id, int placement, std::vector<Unit> units, std::vector<Trait> traits) {
        Participant p;
        p.puuid = id;
        p.placement = placement;
        p.units = std::move(units);
        p.traits = std::move(traits);
        return p;
    };
    auto match = [](const char* id, std::vector<Participant> players) {
        Match m;
        m.id = id;
        m.participants = std::move(players);
        return m;
    };
    const std::vector<Match> matches{
        match("1", {player("me", 1, {unit("Jinx", 3), unit("Ashe", 1), unit("Lux", 0)}, {{"Sniper", 2, 1}, {"Mage", 1, 0}}),
                    player("x", 2, {unit("Jinx", 0), unit("Ashe", 0)}, {})}),
        match("2", {player("me", 4, {unit("Jinx", 2), unit("Ashe", 0), unit("Zed", 0)}, {{"Sniper", 2, 1}}),
                    player("x", 1, {unit("Garen", 0)}, {})}),
        match("3", {player("me", 8, {unit("Ahri", 0), unit("Annie", 0)}, {})}),
        match("4", {player("me", 7, {}, {})})};  // an empty board is ignored
    const auto comps = computeComps(matches, "me");
    CHECK(comps.size() == 2);
    CHECK(comps[0].trait == "Sniper" && comps[0].carry == "Jinx");
    CHECK((comps[0].core == std::vector<std::string>{"Ashe", "Jinx"}));  // Lux, Zed: only 50%
    CHECK((comps[0].matchIds == std::vector<std::string>{"1", "2"}));
    CHECK(comps[0].stats.games == 2 && near(comps[0].stats.avgPlacement, 2.5));
    CHECK(near(comps[0].stats.adjustedPlacement, (10 * 5.0 + 5) / 12));  // overall mean is 5
    CHECK(comps[0].stats.opponentBoards == 1 && near(comps[0].stats.opponentPlacement, 2));
    CHECK(comps[1].trait.empty() && comps[1].carry.empty() && comps[1].stats.opponentBoards == 0);
    CHECK(computeComps({}, "me").empty());
}

static void testFilterAndDemo() {
    Database db(":memory:");
    addDemoMatches(db, 30);
    const auto all = db.loadMatches(kDemoPuuid);
    CHECK(all.size() == 30);
    CHECK(applyFilter(all, {0, 14, 0}).size() == 10);
    CHECK(applyFilter(all, {0, 99, 0}).empty());
    const auto last5 = applyFilter(all, {0, 0, 5});
    CHECK(last5.size() == 5 && last5.back().id == all.back().id);
    CHECK(applyFilter(all, {0, 0, 1000}).size() == 30);
}

static void testRateLimiter() {
    // A made-up clock, so the test does not have to sleep.
    RateLimiter limiter({{2, 1s}, {3, 10s}});
    const RateLimiter::Clock::time_point t0{};
    CHECK(limiter.waitTime(t0) == 0s);
    limiter.record(t0);
    limiter.record(t0);
    CHECK(limiter.waitTime(t0) == 1s);       // two already sent this second
    CHECK(limiter.waitTime(t0 + 1s) == 0s);
    limiter.record(t0 + 1s);
    CHECK(limiter.waitTime(t0 + 2s) == 8s);  // three already sent in ten seconds
    CHECK(limiter.waitTime(t0 + 10s) == 0s);
}

/** A random set: each champion has 1 to 3 traits, each activated by 2 or 3 units. */
static SetInfo randomSet(std::mt19937& rng, int champions, int traits) {
    SetInfo set;
    for (int t = 0; t < traits; ++t)
        set.traits.push_back({"T" + std::to_string(t), 2 + static_cast<int>(rng() % 2), false});
    set.traits.push_back({"Unique", 1, true});
    for (int c = 0; c < champions; ++c) {
        std::set<int> own;
        for (std::size_t n = 1 + rng() % 3; own.size() < n;) own.insert(static_cast<int>(rng() % traits));
        if (c == 0) own.insert(traits);
        set.champions.push_back({"C" + std::to_string(c), 1 + static_cast<int>(rng() % 5),
                                 {own.begin(), own.end()}, 0, true});
    }
    return set;
}

static void testDeduction() {
    // Make boards from a known set and check that the same set is deduced.
    std::mt19937 rng(3);
    const SetInfo truth = randomSet(rng, 60, 25);
    const int rarity[] = {0, 1, 2, 4, 6};
    std::vector<Match> matches;
    std::set<std::string> seenActive;
    for (int m = 0; m < 100; ++m) {
        Match match;
        match.setNumber = 9;
        for (int seat = 0; seat < 8; ++seat) {
            std::set<int> board;
            while (board.size() < 8) board.insert(static_cast<int>(rng() % 60));
            std::map<int, int> counts;
            Participant p;
            for (int c : board) {
                p.units.push_back({truth.champions[c].id, 1, {}, rarity[truth.champions[c].cost - 1]});
                for (int t : truth.champions[c].traits) ++counts[t];
            }
            if (rng() % 4 == 0) {  // sometimes an emblem adds one to a trait
                p.units[0].items.push_back("TFT_Item_SomeEmblemItem");
                ++counts[static_cast<int>(rng() % 25)];
            }
            p.units.push_back({"Summon", 1, {}, 99});  // has no traits
            for (const auto& [t, n] : counts) {
                const bool unique = truth.traits[t].unique;
                if (n >= truth.traits[t].activation) seenActive.insert(truth.traits[t].id);
                p.traits.push_back({truth.traits[t].id, n, n >= truth.traits[t].activation ? 1 : 0, unique ? 1 : 3});
            }
            match.participants.push_back(p);
        }
        matches.push_back(match);
    }
    const SetInfo found = deduceSet(matches, 9);
    CHECK(found.boards == 800 && found.champions.size() == 60 && found.traits.size() == 26);
    for (const TraitInfo& t : found.traits)
        for (const TraitInfo& original : truth.traits)
            if (t.id == original.id) {
                // A trait that was never active must be reported as unknown (0).
                CHECK(t.activation == (seenActive.count(t.id) ? original.activation : 0));
                CHECK(t.unique == original.unique);
            }
    int correct = 0;
    for (const ChampionInfo& c : found.champions) {
        const ChampionInfo& original = truth.champions[std::stoi(c.id.substr(1))];
        std::set<std::string> a, b;
        for (int t : c.traits) a.insert(found.traits[t].id);
        for (int t : original.traits) b.insert(truth.traits[t].id);
        if (a == b && c.cost == original.cost && c.certain) ++correct;
    }
    CHECK(correct == 60);
    CHECK(deduceSet(matches, 1).champions.empty() && deduceSet({}, 9).boards == 0);
}

static void testLadder() {
    // Compare with trying every board, on small random sets.
    std::mt19937 rng(5);
    for (int trial = 0; trial < 60; ++trial) {
        const SetInfo set = randomSet(rng, 12, 8);
        LadderQuery query;
        query.maxChampions = 6;
        query.maxCost = trial % 3 == 0 ? 3 : 5;
        for (std::size_t n = rng() % 4; query.emblems.size() < n;) query.emblems.push_back(static_cast<int>(rng() % 8));
        if (trial % 2) query.mustInclude = {static_cast<int>(rng() % 12)};
        const auto boards = solveLadder(set, query, 20s);
        CHECK(boards.size() == 6);
        for (const LadderBoard& b : boards) {
            std::size_t bestTraits = 0;
            int bestCost = 0;
            bool first = true;
            for (unsigned mask = 0; mask < (1u << 12); ++mask) {
                std::vector<int> chosen;
                int cost = 0;
                bool allowed = true;
                for (int c = 0; c < 12; ++c) {
                    const bool required = !query.mustInclude.empty() && query.mustInclude[0] == c;
                    if (!(mask >> c & 1)) { allowed = allowed && !required; continue; }
                    chosen.push_back(c);
                    cost += set.champions[c].cost;
                    allowed = allowed && (required || set.champions[c].cost <= query.maxCost);
                }
                if (!allowed || static_cast<int>(chosen.size()) > b.size) continue;
                const std::size_t traits = activeTraits(set, chosen, query.emblems).size();
                if (first || traits > bestTraits || (traits == bestTraits && cost < bestCost)) {
                    bestTraits = traits;
                    bestCost = cost;
                    first = false;
                }
            }
            CHECK(b.traitsProven && b.costProven);
            CHECK(b.activeTraits.size() == bestTraits && b.cost == bestCost);
        }
    }

    // An emblem cannot go on a champion that already has the trait.
    SetInfo tiny;
    tiny.traits = {{"A", 2, false}};
    tiny.champions = {{"X", 1, {0}, 0, true}, {"Y", 1, {}, 0, true}};
    CHECK(activeTraits(tiny, {0}, {0}).empty() && activeTraits(tiny, {0, 1}, {0}).size() == 1);

    LadderQuery bad;
    bad.maxChampions = 1;
    for (const std::vector<int>& must : {std::vector<int>{0, 0}, {0, 1}, {99}}) {
        bad.mustInclude = must;
        bool threw = false;
        try { solveLadder(tiny, bad, 1s); } catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw);
    }
}

/** A database made by the first version must still open and keep its data. */
static void testMigration() {
    const char* path = "migration_test.db";
    std::remove(path);
    sqlite3* old = nullptr;
    sqlite3_open(path, &old);
    sqlite3_exec(old, R"(
        CREATE TABLE units (match_id TEXT NOT NULL, puuid TEXT NOT NULL, position INTEGER NOT NULL,
            unit_id TEXT NOT NULL, stars INTEGER NOT NULL, PRIMARY KEY (match_id, puuid, position));
        CREATE TABLE traits (match_id TEXT NOT NULL, puuid TEXT NOT NULL, trait_id TEXT NOT NULL,
            num_units INTEGER NOT NULL, style INTEGER NOT NULL, PRIMARY KEY (match_id, puuid, trait_id));
        CREATE TABLE matches (match_id TEXT PRIMARY KEY, played_at INTEGER NOT NULL,
            game_length REAL NOT NULL, queue_id INTEGER NOT NULL, set_number INTEGER NOT NULL);
        CREATE TABLE participants (match_id TEXT, puuid TEXT, name TEXT, placement INTEGER, level INTEGER,
            gold_left INTEGER, players_eliminated INTEGER, last_round INTEGER, time_eliminated REAL, total_damage INTEGER);
        INSERT INTO matches VALUES ('old', 1, 1, 1100, 15);
        INSERT INTO participants VALUES ('old', 'me', '', 3, 8, 0, 0, 30, 1, 1);
        INSERT INTO units VALUES ('old', 'me', 0, 'Jinx', 2);
        INSERT INTO traits VALUES ('old', 'me', 'Sniper', 2, 1);)", nullptr, nullptr, nullptr);
    sqlite3_close(old);
    for (int open = 0; open < 2; ++open) {  // the second time there is nothing to add
        Database db(path);
        if (open == 0) db.saveMatch(parseMatch(kMatchJson));
        const auto matches = db.loadMatches("me");
        CHECK(matches.size() == 2);
        CHECK(matches[0].find("me")->units[0].rarity == -1 && matches[0].find("me")->traits[0].tierTotal == 0);
    }
    std::remove(path);
}

int main() {
    const std::pair<const char*, std::function<void()>> tests[] = {
        {"parser", testParser}, {"database", testDatabase}, {"intervals", testIntervals},
        {"stats", testStats}, {"clustering", testClustering}, {"comps", testComps},
        {"deduction", testDeduction}, {"ladder", testLadder}, {"migration", testMigration}, {"filter and demo", testFilterAndDemo}, {"rate limiter", testRateLimiter}};
    for (const auto& [name, test] : tests) {
        std::cout << "Testing " << name << '\n';
        try {
            test();
        } catch (const std::exception& error) {
            std::cerr << "FAILED with exception: " << error.what() << '\n';
            ++failures;
        }
    }
    std::cout << (failures == 0 ? "All tests passed\n" : "Some tests failed\n");
    return failures == 0 ? 0 : 1;
}
