/**
 * @file config.h
 * User settings: the API key and which account to look up.
 */
#pragma once

#include <string>

struct Config {
    std::string apiKey;
    std::string riotName;
    std::string tag;
    std::string region;  ///< "europe", "americas", "asia" or "sea"
    /** Replaces https://{region}.api.riotgames.com. Only used for testing. */
    std::string apiBase;
};

/**
 * Reads settings from a JSON file. The environment variable RIOT_API_KEY, if
 * set, takes priority over the key in the file.
 * @throws std::runtime_error if the file is missing, malformed or incomplete.
 */
Config loadConfig(const std::string& path);
