/**
 * @file json_output.h
 * Builds the JSON that the dashboard reads.
 */
#pragma once

#include <string>
#include <vector>

#include "models.h"
#include "stats.h"

/**
 * All statistics for one player after filtering, plus the values available for
 * each filter. `matches` must be sorted oldest first.
 */
std::string statsJson(const std::vector<Match>& matches, const std::string& puuid,
                      const std::string& playerName, const Filter& filter, bool demo);

/** Every final board in one match, best placement first. */
std::string matchJson(const Match& match, const std::string& puuid);

/** A JSON object with a single text field, e.g. {"error": "..."}. */
std::string messageJson(const char* key, const std::string& text);
