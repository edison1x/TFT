#include "riot_api.h"

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <thread>

#include <rapidjson/document.h>

#include "match_parser.h"

using namespace std::chrono_literals;

// Limits for development and personal keys: 20 per second and 100 per 2 minutes.
RiotApi::RiotApi(const Config& config)
    : config_(config), limiter_({{20, 1s}, {100, 120s}}) {}

std::string RiotApi::base(const std::string& region) const {
    if (!config_.apiBase.empty()) return config_.apiBase;
    return "https://" + region + ".api.riotgames.com";
}

std::string RiotApi::request(const std::string& url) {
    const int maxAttempts = 3;
    for (int attempt = 1;; ++attempt) {
        limiter_.acquire();
        // The key goes in a header rather than the URL, as URLs often get logged.
        const HttpResponse response = http_.get(url, "X-Riot-Token: " + config_.apiKey);

        if (response.status == 200) return response.body;
        if (response.status == 401 || response.status == 403)
            throw std::runtime_error("Riot rejected the API key. Development keys expire "
                "after 24 hours: get a new one at https://developer.riotgames.com");
        if (response.status == 404)
            throw std::runtime_error("Riot could not find that account or match. "
                "Check riot_name, tag and region.");

        // 429 = too many requests, 5xx = a problem at Riot's end. Both may pass.
        const bool temporary = response.status == 429 || response.status >= 500;
        if (!temporary || attempt == maxAttempts)
            throw std::runtime_error("Riot API error: HTTP " + std::to_string(response.status));
        const long backoff = 1L << (attempt - 1);  // 1s, then 2s
        std::this_thread::sleep_for(std::chrono::seconds(std::max(response.retryAfter, backoff)));
    }
}

std::string RiotApi::fetchPuuid(const std::string& name, const std::string& tag) {
    // Accounts are not served from "sea", but any other region can look them up.
    const std::string region = config_.region == "sea" ? "asia" : config_.region;
    const std::string body = request(base(region) + "/riot/account/v1/accounts/by-riot-id/" +
                                     http_.encode(name) + "/" + http_.encode(tag));
    rapidjson::Document doc;
    doc.Parse(body.c_str());
    if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("puuid") || !doc["puuid"].IsString())
        throw std::runtime_error("Unexpected account data from Riot.");
    return doc["puuid"].GetString();
}

std::vector<std::string> RiotApi::fetchMatchIds(const std::string& puuid, int start, int count) {
    const std::string body = request(base(config_.region) + "/tft/match/v1/matches/by-puuid/" +
        puuid + "/ids?start=" + std::to_string(start) + "&count=" + std::to_string(count));
    rapidjson::Document doc;
    doc.Parse(body.c_str());
    if (doc.HasParseError() || !doc.IsArray())
        throw std::runtime_error("Unexpected match list from Riot.");
    std::vector<std::string> ids;
    for (const auto& id : doc.GetArray())
        if (id.IsString()) ids.push_back(id.GetString());
    return ids;
}

Match RiotApi::fetchMatch(const std::string& matchId) {
    return parseMatch(request(base(config_.region) + "/tft/match/v1/matches/" + matchId));
}
