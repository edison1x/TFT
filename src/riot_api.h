/**
 * @file riot_api.h
 * The three Riot API calls we need.
 */
#pragma once

#include <string>
#include <vector>

#include "config.h"
#include "http_client.h"
#include "models.h"
#include "rate_limiter.h"

class RiotApi {
public:
    explicit RiotApi(const Config& config);

    /** Looks up an account's permanent id (puuid) from its Riot ID. */
    std::string fetchPuuid(const std::string& name, const std::string& tag);

    /**
     * Fetches match ids, newest first.
     * @param start how many of the newest matches to skip
     * @param count how many ids to return
     */
    std::vector<std::string> fetchMatchIds(const std::string& puuid, int start, int count);

    Match fetchMatch(const std::string& matchId);

private:
    /**
     * Sends a request, waiting for the rate limit and retrying temporary errors.
     * @throws std::runtime_error with a readable message if it still fails.
     */
    std::string request(const std::string& url);

    /** @return the start of a URL for a region, e.g. "https://europe.api.riotgames.com" */
    std::string base(const std::string& region) const;

    Config config_;
    HttpClient http_;
    RateLimiter limiter_;
};
