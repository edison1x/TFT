# TFT Stats Tool
## Inspiration 
At a Data Science careers event, I heard about a project that involved analysing statistics for league of legends matches using the riot API. This inspired me to create something similar but for a game I play, Teamfight Tactics (TFT), which was also developed by riot. 
I also wanted to learn C++.


## What it does
After you finish a game, the program downloads it from the Riot API, stores it in a local database and shows your statistics on a dashboard in your browser:

- average placement, top 4 rate and win rate, with 95% confidence intervals
- placement counts and your trend over time
- your results with each trait, unit and item
- how your level, gold and damage compare with your opponents'
- every player's final board in each match

It only reads finished games. Nothing runs during a match.

## Setup (Windows)
1. Install [MSYS2](https://www.msys2.org), open the **MSYS2 MINGW64** terminal and run:
   ```bash
   pacman -S --needed mingw-w64-x86_64-{gcc,gdb,cmake,ninja,curl,rapidjson,sqlite3}
   ```
2. In the project folder, build the program:
   ```bash
   cmake -S . -B build -G Ninja && cmake --build build
   ```
3. Try it with made-up data, then open http://localhost:8080:
   ```bash
   ./build/tft serve --demo
   ```

On Ubuntu, install `g++ cmake libcurl4-openssl-dev rapidjson-dev libsqlite3-dev` and leave out `-G Ninja`.

## Using your own matches
1. Get a key from the [Riot developer portal](https://developer.riotgames.com). Development keys expire after 24 hours.
2. Copy `config.example.json` to `config.json` and fill it in. `region` is `europe`, `americas`, `asia` or `sea`. Git ignores this file, so your key stays private. You can also put the key in the environment variable `RIOT_API_KEY`.
3. Run the program from the project folder:

| Command | What it does |
|---|---|
| `./build/tft sync 90` | Download your newest 90 matches |
| `./build/tft serve` | Start the dashboard; press **Refresh matches** after a game |
| `./build/tft stats` | Print a short summary |

Riot allows 100 requests every 2 minutes, so longer downloads pause and then continue by themselves.

## How it works
```
Riot API -> riot_api -> match_parser -> database (SQLite) -> stats -> server -> web/
```

| Files in `src/` | Job |
|---|---|
| `http_client`, `rate_limiter`, `riot_api` | Send requests within Riot's limits and retry temporary errors |
| `match_parser` | Turn Riot's JSON into C++ types, checking every field |
| `database` | Store matches, so each is only downloaded once |
| `sync` | Work out which matches are missing and fetch them |
| `stats` | All calculations, as pure functions |
| `json_output`, `server` | Serve the dashboard, on this computer only |
| `demo` | Made-up matches for trying the dashboard |

## Statistics
- **Mean placement:** x̄ ± t · s / √n, where t is the 0.975 quantile of Student's t distribution with n − 1 degrees of freedom. This assumes that games are independent and identically distributed, which is only roughly true: you improve, and the game gets patched.
- **Top 4 and win rate:** Wilson score intervals, which behave well for small n.
- **Adjusted placement:** (10 · m + sum of placements) / (10 + n), where m is your overall mean. This stops something you played once from topping the table. The 10 is a judgement call.
- **You against your lobbies:** the interval is for the mean of (your value − your opponents' average) over games.

With many traits, units and items, some will look good or bad by chance alone. None of these numbers show cause and effect.

## Tests
```bash
ctest --test-dir build --output-on-failure
```
