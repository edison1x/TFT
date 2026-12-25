/**
 * @file json_output.h
 * Builds the JSON that the dashboard reads.
 */
#pragma once

#include <string>
#include <vector>

#include "ladder.h"
#include "models.h"
#include "set_info.h"
#include "stats.h"

/**
 * All statistics for one player after filtering, plus the values available for
 * each filter. `matches` must be sorted oldest first.
 */
std::string statsJson(const std::vector<Match>& matches, const std::string& puuid,
                      const std::string& playerName, const Filter& filter, bool demo);

/** Every final board in one match, best placement first. */
std::string matchJson(const Match& match, const std::string& puuid);

/** The champions and traits of a set, plus the sets there are matches for. */
std::string setJson(const SetInfo& set, const std::vector<int>& availableSets);

/** The boards found by the Trait Ladder solver. */
std::string ladderJson(const std::vector<LadderBoard>& boards);

/** A JSON object with a single text field, e.g. {"error": "..."}. */
std::string messageJson(const char* key, const std::string& text);
