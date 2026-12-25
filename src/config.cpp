#include "config.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include <rapidjson/document.h>

Config loadConfig(const std::string& path) {
    std::ifstream file(path);
    if (!file)
        throw std::runtime_error("Cannot open " + path +
            ". Copy config.example.json to config.json and fill it in.");
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());

    rapidjson::Document doc;
    doc.Parse(text.c_str());
    if (doc.HasParseError() || !doc.IsObject())
        throw std::runtime_error(path + " is not valid JSON.");

    // Returns a setting, or "" if it is missing.
    auto read = [&doc](const char* key) -> std::string {
        auto it = doc.FindMember(key);
        return it != doc.MemberEnd() && it->value.IsString() ? it->value.GetString() : "";
    };

    Config config{read("api_key"), read("riot_name"), read("tag"), read("region"), read("api_base")};
    if (const char* key = std::getenv("RIOT_API_KEY")) config.apiKey = key;

    if (config.apiKey.empty() || config.riotName.empty() || config.tag.empty())
        throw std::runtime_error(path + " needs api_key, riot_name and tag.");
    if (config.region != "europe" && config.region != "americas" &&
        config.region != "asia" && config.region != "sea")
        throw std::runtime_error("region must be europe, americas, asia or sea.");
    return config;
}
