#include "json_output.h"

#include <algorithm>
#include <set>

#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include "comps.h"

namespace {

using Writer = rapidjson::Writer<rapidjson::StringBuffer>;

// Small helpers that write one "key": value pair.
void field(Writer& w, const char* key, const std::string& v) { w.Key(key); w.String(v.c_str()); }
void field(Writer& w, const char* key, int v) { w.Key(key); w.Int(v); }
void field(Writer& w, const char* key, double v) { w.Key(key); w.Double(v); }
void field(Writer& w, const char* key, bool v) { w.Key(key); w.Bool(v); }

void writeEstimate(Writer& w, const char* key, const Estimate& e) {
    w.Key(key);
    w.StartObject();
    field(w, "n", e.n);
    field(w, "mean", e.mean);
    if (e.hasInterval) {
        field(w, "low", e.low);
        field(w, "high", e.high);
    }
    w.EndObject();
}

template <typename Container>
void writeIntegers(Writer& w, const char* key, const Container& values) {
    w.Key(key);
    w.StartArray();
    for (int v : values) w.Int(v);
    w.EndArray();
}

void writeStrings(Writer& w, const char* key, const std::vector<std::string>& values) {
    w.Key(key);
    w.StartArray();
    for (const std::string& v : values) w.String(v.c_str());
    w.EndArray();
}

/** Writes a group's results as fields of the current object. */
void writeGroupStats(Writer& w, const GroupStats& g) {
    field(w, "games", g.games);
    field(w, "avg", g.avgPlacement);
    field(w, "adjusted", g.adjustedPlacement);
    field(w, "top4", g.top4Rate);
    if (g.opponentBoards > 0) field(w, "opponentAvg", g.opponentPlacement);
    field(w, "opponentBoards", g.opponentBoards);
}

void writeComps(Writer& w, const std::vector<Comp>& comps) {
    w.Key("comps");
    w.StartArray();
    for (const Comp& c : comps) {
        w.StartObject();
        field(w, "trait", c.trait);
        field(w, "carry", c.carry);
        writeStrings(w, "core", c.core);
        writeStrings(w, "matchIds", c.matchIds);
        writeGroupStats(w, c.stats);
        w.EndObject();
    }
    w.EndArray();
}

void writeGroups(Writer& w, const char* key, const std::vector<GroupStats>& groups) {
    w.Key(key);
    w.StartArray();
    for (const GroupStats& g : groups) {
        w.StartObject();
        field(w, "id", g.id);
        writeGroupStats(w, g);
        w.EndObject();
    }
    w.EndArray();
}

/** Writes a player's result and board as fields of the current object. */
void writePlayer(Writer& w, const Participant& p) {
    field(w, "placement", p.placement);
    field(w, "level", p.level);
    field(w, "gold", p.goldLeft);
    field(w, "damage", p.totalDamage);
    field(w, "eliminated", p.playersEliminated);
    field(w, "round", roundName(p.lastRound));
    w.Key("units");
    w.StartArray();
    for (const Unit& u : p.units) {
        w.StartObject();
        field(w, "id", u.id);
        field(w, "stars", u.stars);
        writeStrings(w, "items", u.items);
        w.EndObject();
    }
    w.EndArray();
    w.Key("traits");
    w.StartArray();
    for (const Trait& t : p.traits) {
        if (t.style == 0) continue;  // inactive
        w.StartObject();
        field(w, "id", t.id);
        field(w, "units", t.numUnits);
        w.EndObject();
    }
    w.EndArray();
}

void writeMatchInfo(Writer& w, const Match& m) {
    field(w, "id", m.id);
    w.Key("playedAt");
    w.Int64(m.playedAt);
    field(w, "queue", m.queueId);
    field(w, "set", m.setNumber);
    field(w, "length", m.gameLength);
}

}  // namespace

std::string statsJson(const std::vector<Match>& matches, const std::string& puuid,
                      const std::string& playerName, const Filter& filter, bool demo) {
    const std::vector<Match> selected = applyFilter(matches, filter);
    const Overview overview = computeOverview(selected, puuid);
    std::set<int> queues, sets;
    for (const Match& m : matches) {
        queues.insert(m.queueId);
        sets.insert(m.setNumber);
    }

    rapidjson::StringBuffer buffer;
    Writer w(buffer);
    w.StartObject();
    field(w, "player", playerName);
    field(w, "demo", demo);
    field(w, "totalMatches", static_cast<int>(matches.size()));
    writeIntegers(w, "queues", queues);
    writeIntegers(w, "sets", sets);

    writeEstimate(w, "placement", overview.placement);
    writeEstimate(w, "top4", overview.top4Rate);
    writeEstimate(w, "wins", overview.winRate);
    w.Key("placementCounts");
    w.StartArray();
    for (int count : overview.placementCounts) w.Int(count);
    w.EndArray();

    writeComps(w, computeComps(selected, puuid));
    writeGroups(w, "units", computeGroups(selected, puuid, GroupBy::Unit));
    writeGroups(w, "items", computeGroups(selected, puuid, GroupBy::Item));
    writeGroups(w, "traits", computeGroups(selected, puuid, GroupBy::Trait));

    w.Key("lobby");
    w.StartArray();
    for (const LobbyComparison& c : compareWithLobby(selected, puuid)) {
        w.StartObject();
        field(w, "metric", c.metric);
        field(w, "mine", c.mine);
        field(w, "lobby", c.lobby);
        writeEstimate(w, "difference", c.difference);
        w.EndObject();
    }
    w.EndArray();

    w.Key("matches");
    w.StartArray();
    for (const Match& m : selected) {
        const Participant* me = m.find(puuid);
        if (!me) continue;
        w.StartObject();
        writeMatchInfo(w, m);
        writePlayer(w, *me);
        w.EndObject();
    }
    w.EndArray();
    w.EndObject();
    return buffer.GetString();
}

std::string matchJson(const Match& match, const std::string& puuid) {
    std::vector<Participant> players = match.participants;
    std::stable_sort(players.begin(), players.end(), [](const Participant& a, const Participant& b) {
        return a.placement < b.placement;
    });
    rapidjson::StringBuffer buffer;
    Writer w(buffer);
    w.StartObject();
    writeMatchInfo(w, match);
    w.Key("players");
    w.StartArray();
    for (const Participant& p : players) {
        w.StartObject();
        field(w, "name", p.name);
        field(w, "me", p.puuid == puuid);
        writePlayer(w, p);
        w.EndObject();
    }
    w.EndArray();
    w.EndObject();
    return buffer.GetString();
}

std::string setJson(const SetInfo& set, const std::vector<int>& availableSets) {
    rapidjson::StringBuffer buffer;
    Writer w(buffer);
    w.StartObject();
    field(w, "set", set.setNumber);
    field(w, "boards", set.boards);
    writeIntegers(w, "sets", availableSets);
    w.Key("traits");
    w.StartArray();
    for (const TraitInfo& t : set.traits) {
        w.StartObject();
        field(w, "id", t.id);
        field(w, "activation", t.activation);
        field(w, "unique", t.unique);
        w.EndObject();
    }
    w.EndArray();
    w.Key("champions");
    w.StartArray();
    for (const ChampionInfo& c : set.champions) {
        w.StartObject();
        field(w, "id", c.id);
        field(w, "cost", c.cost);
        field(w, "boards", c.boards);
        field(w, "certain", c.certain);
        writeIntegers(w, "traits", c.traits);
        w.EndObject();
    }
    w.EndArray();
    w.EndObject();
    return buffer.GetString();
}

std::string ladderJson(const std::vector<LadderBoard>& boards) {
    rapidjson::StringBuffer buffer;
    Writer w(buffer);
    w.StartArray();
    for (const LadderBoard& b : boards) {
        w.StartObject();
        field(w, "size", b.size);
        field(w, "cost", b.cost);
        field(w, "traitsProven", b.traitsProven);
        field(w, "costProven", b.costProven);
        writeIntegers(w, "champions", b.champions);
        writeIntegers(w, "traits", b.activeTraits);
        w.EndObject();
    }
    w.EndArray();
    return buffer.GetString();
}

std::string messageJson(const char* key, const std::string& text) {
    rapidjson::StringBuffer buffer;
    Writer w(buffer);
    w.StartObject();
    field(w, key, text);
    w.EndObject();
    return buffer.GetString();
}
