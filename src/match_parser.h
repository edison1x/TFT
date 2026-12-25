/**
 * @file match_parser.h
 * Converts Riot's match JSON into our own types.
 */
#pragma once

#include <stdexcept>
#include <string>

#include "models.h"

/** Thrown when match data is not in the form we expect. */
struct MatchParseError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

/**
 * Parses the body of a tft-match-v1 "match by id" response.
 * @throws MatchParseError if the JSON is malformed or lacks a required field.
 */
Match parseMatch(const std::string& json);
