#include "match_parser.h"

#include <set>

#include <rapidjson/document.h>

using rapidjson::Value;

namespace {

// RapidJSON aborts the program if you read a missing field or the wrong type,
// so every read goes through a helper that checks first.

/** @return a required member, or throws naming the missing field. */
const Value& require(const Value& object, const char* key) {
    if (object.IsObject()) {
        auto it = object.FindMember(key);
        if (it != object.MemberEnd()) return it->value;
    }
    throw MatchParseError(std::string("Match data is missing \"") + key + "\"");
}

double requireNumber(const Value& object, const char* key) {
    const Value& value = require(object, key);
    if (!value.IsNumber())
        throw MatchParseError(std::string("Match field \"") + key + "\" is not a number");
    return value.GetDouble();
}

int requireInt(const Value& object, const char* key) {
    return static_cast<int>(requireNumber(object, key));
}

std::string requireString(const Value& object, const char* key) {
    const Value& value = require(object, key);
    if (!value.IsString())
        throw MatchParseError(std::string("Match field \"") + key + "\" is not text");
    return value.GetString();
}

const Value& requireArray(const Value& object, const char* key) {
    const Value& value = require(object, key);
    if (!value.IsArray())
        throw MatchParseError(std::string("Match field \"") + key + "\" is not a list");
    return value;
}

/** @return an optional string member, or "" if it is absent. */
std::string optionalString(const Value& object, const char* key) {
    auto it = object.FindMember(key);
    return it != object.MemberEnd() && it->value.IsString() ? it->value.GetString() : "";
}

Participant parseParticipant(const Value& json) {
    Participant p;
    p.puuid = requireString(json, "puuid");
    p.placement = requireInt(json, "placement");
    p.level = requireInt(json, "level");
    p.goldLeft = requireInt(json, "gold_left");
    p.playersEliminated = requireInt(json, "players_eliminated");
    p.lastRound = requireInt(json, "last_round");
    p.timeEliminated = requireNumber(json, "time_eliminated");
    p.totalDamage = requireInt(json, "total_damage_to_players");

    const std::string name = optionalString(json, "riotIdGameName");
    if (!name.empty()) p.name = name + "#" + optionalString(json, "riotIdTagline");

    for (const Value& unitJson : requireArray(json, "units").GetArray()) {
        Unit unit;
        unit.id = requireString(unitJson, "character_id");
        unit.stars = requireInt(unitJson, "tier");
        if (unitJson.HasMember("rarity")) unit.rarity = requireInt(unitJson, "rarity");
        auto items = unitJson.FindMember("itemNames");  // absent in some old matches
        if (items != unitJson.MemberEnd() && items->value.IsArray())
            for (const Value& item : items->value.GetArray())
                if (item.IsString()) unit.items.push_back(item.GetString());
        p.units.push_back(unit);
    }
    for (const Value& traitJson : requireArray(json, "traits").GetArray()) {
        Trait trait;
        trait.id = requireString(traitJson, "name");
        trait.numUnits = requireInt(traitJson, "num_units");
        trait.style = requireInt(traitJson, "style");
        if (traitJson.HasMember("tier_total")) trait.tierTotal = requireInt(traitJson, "tier_total");
        p.traits.push_back(trait);
    }
    return p;
}

}  // namespace

Match parseMatch(const std::string& json) {
    rapidjson::Document doc;
    doc.Parse(json.c_str());
    if (doc.HasParseError()) throw MatchParseError("Match data is not valid JSON");

    Match match;
    match.id = requireString(require(doc, "metadata"), "match_id");
    const Value& info = require(doc, "info");
    match.playedAt = static_cast<std::int64_t>(requireNumber(info, "game_datetime"));
    match.gameLength = requireNumber(info, "game_length");
    // Riot has used both spellings for this field.
    match.queueId = info.HasMember("queue_id") ? requireInt(info, "queue_id")
                                               : requireInt(info, "queueId");
    match.setNumber = requireInt(info, "tft_set_number");
    std::set<std::string> seen;
    for (const Value& json : requireArray(info, "participants").GetArray()) {
        Participant p = parseParticipant(json);
        // Bots can share one id, but the database needs ids to be unique in a match.
        const std::string original = p.puuid;
        for (int n = 2; !seen.insert(p.puuid).second; ++n)
            p.puuid = original + "-" + std::to_string(n);
        match.participants.push_back(p);
    }
    return match;
}
