/**
 * @file demo.h
 * Made-up matches, for trying the dashboard without an API key.
 */
#pragma once

#include "database.h"

extern const char* const kDemoPuuid;

/** Fills the database with random (but repeatable) matches. */
void addDemoMatches(Database& db, int count);
