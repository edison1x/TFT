#include "database.h"

#include <stdexcept>
#include <unordered_map>

#include <sqlite3.h>

namespace {

// One table per kind of thing. A unit is identified by its position on the
// board because a player can field the same champion twice.
const char* kSchema = R"sql(
CREATE TABLE IF NOT EXISTS accounts (
    riot_id TEXT PRIMARY KEY COLLATE NOCASE,
    puuid   TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS matches (
    match_id    TEXT PRIMARY KEY,
    played_at   INTEGER NOT NULL,
    game_length REAL    NOT NULL,
    queue_id    INTEGER NOT NULL,
    set_number  INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS participants (
    match_id           TEXT NOT NULL REFERENCES matches(match_id),
    puuid              TEXT NOT NULL,
    name               TEXT NOT NULL,
    placement          INTEGER NOT NULL,
    level              INTEGER NOT NULL,
    gold_left          INTEGER NOT NULL,
    players_eliminated INTEGER NOT NULL,
    last_round         INTEGER NOT NULL,
    time_eliminated    REAL    NOT NULL,
    total_damage       INTEGER NOT NULL,
    PRIMARY KEY (match_id, puuid)
);
CREATE INDEX IF NOT EXISTS participants_by_player ON participants(puuid);
CREATE TABLE IF NOT EXISTS units (
    match_id TEXT NOT NULL, puuid TEXT NOT NULL, position INTEGER NOT NULL,
    unit_id  TEXT NOT NULL, stars INTEGER NOT NULL,
    rarity INTEGER NOT NULL DEFAULT -1,
    PRIMARY KEY (match_id, puuid, position)
);
CREATE TABLE IF NOT EXISTS unit_items (
    match_id TEXT NOT NULL, puuid TEXT NOT NULL, position INTEGER NOT NULL,
    slot     INTEGER NOT NULL, item_id TEXT NOT NULL,
    PRIMARY KEY (match_id, puuid, position, slot)
);
CREATE TABLE IF NOT EXISTS traits (
    match_id TEXT NOT NULL, puuid TEXT NOT NULL, trait_id TEXT NOT NULL,
    num_units INTEGER NOT NULL, style INTEGER NOT NULL,
    tier_total INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (match_id, puuid, trait_id)
);
)sql";

/**
 * A prepared SQL statement, freed automatically.
 * Values are always bound to "?" placeholders and never pasted into the SQL
 * text, so a strange player name cannot change the meaning of a query.
 */
class Statement {
public:
    Statement(sqlite3* db, const char* sql) : db_(db) {
        if (sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr) != SQLITE_OK) fail();
    }
    ~Statement() { sqlite3_finalize(stmt_); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    Statement& bind(const std::string& v) {
        return check(sqlite3_bind_text(stmt_, ++bound_, v.c_str(), -1, SQLITE_TRANSIENT));
    }
    Statement& bind(std::int64_t v) { return check(sqlite3_bind_int64(stmt_, ++bound_, v)); }
    Statement& bind(int v) { return bind(static_cast<std::int64_t>(v)); }
    Statement& bind(double v) { return check(sqlite3_bind_double(stmt_, ++bound_, v)); }

    /** Moves to the next result row. @return false when there are none left. */
    bool step() {
        const int code = sqlite3_step(stmt_);
        if (code == SQLITE_ROW) return true;
        if (code == SQLITE_DONE) return false;
        fail();
    }

    /** Runs a statement that returns no rows and makes it ready for reuse. */
    void run() {
        step();
        sqlite3_reset(stmt_);
        bound_ = 0;
    }

    std::string text(int column) const {
        const unsigned char* t = sqlite3_column_text(stmt_, column);
        return t ? reinterpret_cast<const char*>(t) : "";
    }
    std::int64_t integer(int column) const { return sqlite3_column_int64(stmt_, column); }
    int number(int column) const { return sqlite3_column_int(stmt_, column); }
    double real(int column) const { return sqlite3_column_double(stmt_, column); }

private:
    [[noreturn]] void fail() const {
        throw std::runtime_error(std::string("Database error: ") + sqlite3_errmsg(db_));
    }
    Statement& check(int code) {
        if (code != SQLITE_OK) fail();
        return *this;
    }

    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
    int bound_ = 0;  ///< number of placeholders filled in so far
};

}  // namespace

Database::Database(const std::string& path) {
    if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
        const std::string message = sqlite3_errmsg(db_);
        sqlite3_close(db_);
        throw std::runtime_error("Cannot open database " + path + ": " + message);
    }
    sqlite3_busy_timeout(db_, 5000);  // wait if another copy of the program is writing
    try {
        execute(kSchema);
        addColumnIfMissing("units", "rarity", "INTEGER NOT NULL DEFAULT -1");
        addColumnIfMissing("traits", "tier_total", "INTEGER NOT NULL DEFAULT 0");
    } catch (...) {
        sqlite3_close(db_);  // the destructor does not run if a constructor throws
        throw;
    }
}

Database::~Database() { sqlite3_close(db_); }

void Database::execute(const char* sql) {
    if (sqlite3_exec(db_, sql, nullptr, nullptr, nullptr) != SQLITE_OK)
        throw std::runtime_error(std::string("Database error: ") + sqlite3_errmsg(db_));
}

void Database::addColumnIfMissing(const std::string& table, const std::string& column,
                                  const std::string& type) {
    {
        Statement find(db_, "SELECT 1 FROM pragma_table_info(?) WHERE name = ?");
        if (find.bind(table).bind(column).step()) return;
    }
    execute(("ALTER TABLE " + table + " ADD COLUMN " + column + " " + type).c_str());
}

bool Database::hasMatch(const std::string& matchId) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement query(db_, "SELECT 1 FROM matches WHERE match_id = ?");
    return query.bind(matchId).step();
}

void Database::saveMatch(const Match& match) {
    std::lock_guard<std::mutex> lock(mutex_);
    // A transaction is all-or-nothing, so a crash cannot leave half a match.
    // It is also far faster than committing each row separately.
    execute("BEGIN IMMEDIATE");
    try {
        Statement insertMatch(db_, "INSERT OR IGNORE INTO matches VALUES (?,?,?,?,?)");
        insertMatch.bind(match.id).bind(match.playedAt).bind(match.gameLength)
                   .bind(match.queueId).bind(match.setNumber).run();
        const bool isNew = sqlite3_changes(db_) > 0;

        Statement player(db_, "INSERT INTO participants VALUES (?,?,?,?,?,?,?,?,?,?)");
        Statement unit(db_, "INSERT INTO units VALUES (?,?,?,?,?,?)");
        Statement item(db_, "INSERT INTO unit_items VALUES (?,?,?,?,?)");
        Statement trait(db_, "INSERT OR IGNORE INTO traits VALUES (?,?,?,?,?,?)");
        if (isNew) {
            for (const Participant& p : match.participants) {
                player.bind(match.id).bind(p.puuid).bind(p.name).bind(p.placement).bind(p.level)
                      .bind(p.goldLeft).bind(p.playersEliminated).bind(p.lastRound)
                      .bind(p.timeEliminated).bind(p.totalDamage).run();
                for (int i = 0; i < static_cast<int>(p.units.size()); ++i) {
                    const Unit& u = p.units[i];
                    unit.bind(match.id).bind(p.puuid).bind(i).bind(u.id).bind(u.stars).bind(u.rarity).run();
                    for (int slot = 0; slot < static_cast<int>(u.items.size()); ++slot)
                        item.bind(match.id).bind(p.puuid).bind(i).bind(slot).bind(u.items[slot]).run();
                }
                for (const Trait& t : p.traits)
                    trait.bind(match.id).bind(p.puuid).bind(t.id).bind(t.numUnits).bind(t.style)
                         .bind(t.tierTotal).run();
            }
        }
        execute("COMMIT");
    } catch (...) {
        sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

std::vector<Match> Database::loadMatches(const std::string& puuid) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Match> matches;
    std::unordered_map<std::string, std::size_t> indexOf;  // match id -> position

    // Four queries in total, rather than several per match.
    const std::string mine = " WHERE match_id IN (SELECT match_id FROM participants WHERE puuid = ?) ";

    Statement m(db_, ("SELECT match_id, played_at, game_length, queue_id, set_number FROM matches" +
                      mine + "ORDER BY played_at, match_id").c_str());
    m.bind(puuid);
    while (m.step()) {
        Match match;
        match.id = m.text(0);
        match.playedAt = m.integer(1);
        match.gameLength = m.real(2);
        match.queueId = m.number(3);
        match.setNumber = m.number(4);
        indexOf[match.id] = matches.size();
        matches.push_back(match);
    }

    Statement p(db_, ("SELECT match_id, puuid, name, placement, level, gold_left, players_eliminated,"
                      " last_round, time_eliminated, total_damage FROM participants" +
                      mine + "ORDER BY match_id, placement, puuid").c_str());
    p.bind(puuid);
    while (p.step()) {
        Participant player;
        player.puuid = p.text(1);
        player.name = p.text(2);
        player.placement = p.number(3);
        player.level = p.number(4);
        player.goldLeft = p.number(5);
        player.playersEliminated = p.number(6);
        player.lastRound = p.number(7);
        player.timeEliminated = p.real(8);
        player.totalDamage = p.number(9);
        matches[indexOf.at(p.text(0))].participants.push_back(player);
    }

    // Finds the already-loaded player that a unit or trait row belongs to.
    auto owner = [&](const std::string& matchId, const std::string& id) -> Participant& {
        for (Participant& q : matches[indexOf.at(matchId)].participants)
            if (q.puuid == id) return q;
        throw std::runtime_error("Database error: board without a player");
    };

    // One row per item; a unit without items gives one row with a NULL item.
    Statement u(db_, ("SELECT match_id, puuid, position, unit_id, stars, item_id, rarity"
                      " FROM units LEFT JOIN unit_items USING (match_id, puuid, position)" +
                      mine + "ORDER BY match_id, puuid, position, slot").c_str());
    u.bind(puuid);
    while (u.step()) {
        Participant& player = owner(u.text(0), u.text(1));
        if (u.number(2) == static_cast<int>(player.units.size()))
            player.units.push_back({u.text(3), u.number(4), {}, u.number(6)});
        const std::string item = u.text(5);
        if (!item.empty()) player.units.back().items.push_back(item);
    }

    Statement t(db_, ("SELECT match_id, puuid, trait_id, num_units, style, tier_total FROM traits" + mine +
                      "ORDER BY match_id, puuid, style DESC, num_units DESC, trait_id").c_str());
    t.bind(puuid);
    while (t.step())
        owner(t.text(0), t.text(1)).traits.push_back({t.text(2), t.number(3), t.number(4), t.number(5)});
    return matches;
}

void Database::savePuuid(const std::string& riotId, const std::string& puuid) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement s(db_, "INSERT OR REPLACE INTO accounts VALUES (?,?)");
    s.bind(riotId).bind(puuid).run();
}

std::string Database::findPuuid(const std::string& riotId) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement s(db_, "SELECT puuid FROM accounts WHERE riot_id = ?");
    return s.bind(riotId).step() ? s.text(0) : "";
}
