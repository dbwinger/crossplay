# Camp to Empire Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A city-building game on the Games shelf whose only income is right answers in LEARN, written to a shared wallet.

**Architecture:** Three freestanding, host-tested layers (the `wallet::` contract, the `empire::` rules/map/events/save, and LEARN's `Study` reporting what each answer was) under thin device code (`WalletStore`, `EmpireActivity`) that does the SD card, the clock and the drawing. Screens other than the map are Toybox builders over plain models; the map is hand-drawn from SVG line art rasterized by the SDK's `gen_icons.py`. Two stages: Stage 1 (Tasks 1-11) is playable through Town; Stage 2 (Tasks 12-13) adds the City and Kingdom buildings.

**Tech Stack:** C++20 on ESP32-S3 (PlatformIO, `-e sticky`), freestanding C++17 for host tests, FreeInkUI via `src/apps_local/ui/ToyboxScreen.h`, SVG + `freeink-sdk/libs/assets/Icons/tools/gen_icons.py`.

**Spec:** [`docs/superpowers/specs/2026-12-08-camp-to-empire-design.md`](../specs/2026-12-08-camp-to-empire-design.md). Read it before any task.

## Global Constraints

- Work only in `/home/dbwinger/dev/crossplay/.claude/worktrees/camp-to-empire` (branch `feature/camp-to-empire`). Every shell command starts with `cd` to that path (AGENTS.md "Every command carries its own `cd`").
- Read `docs/building-apps.md` sections 1-2 before any screen or activity work; follow `src/apps_local/clock/` and `src/apps_local/learn/` as the house pattern (Core/Store freestanding, Activity does IO).
- Freestanding files include only the standard library (and `lib/Utf8` if needed): no `HalStorage`, no ArduinoJson, no renderer. Host suites compile with `-std=c++17 -O2 -Wall -Wextra -Werror`.
- **Deviation from the spec's "JSON"**: the wallet and the save are line-based text files in the `ClockStore` style, because host suites must not include ArduinoJson (`host-tests/weather/run.sh` says why). Unknown wallet lines are preserved, which is what the spec's "keys it does not know survive" asks for.
- Atomic writes: write `<path>.tmp`, then `Storage.replaceFile` (`LearnStore.cpp:39-56`).
- No bare `new`; `makeUniqueNoThrow` (`lib/Memory/Memory.h`). The `City` struct is heap-allocated once in `onEnter`.
- Logging via `LOG_INF/LOG_ERR` with tag `"EMPIRE"` / `"WALLET"`. UI text is literal English like every other `src/apps_local` app (LEARN uses no `tr()`). American spelling.
- Values (copy exactly): pay Flip 10, Choice 20, TrueFalse 20, Written 70; level thresholds 0/15/50/120/400/1000; house capacity 12, 16 with Bus depot, 20 with Train station; event chance 1-in-4, 1-in-6 with Barracks; repair = cost/2, cost/4 with Mine.
- Commit messages `feat(empire): ...` / `feat(learn): ...` / `feat(wallet): ...`, no assistant co-author trailer (AGENTS.md Git rule 4). Verify before each commit with `./scripts_local/check.sh --tests` and read the verdict with `grep -o 'CHECKSH-VERDICT: [a-z-]*'`.
- Never push.

## Review Focus

1. **A torn or corrupt `/.crosspoint/wallet.json`**: he must not silently lose his balance. Expected: unreadable file renamed `.bad`, logged, treated as zero; a torn last line drops only that line. Tests in Task 1 (`torn_line_dropped`) and Task 2 (manual check listed).
2. **Clock unset or moved backward**: Money still paid; `studyDays`, `streakDays`, houses and events never move backward or fire. Tests in Task 1 (`backward_day_ignored`, `unset_clock_pays_without_days`) and Task 6 (`no_event_with_unset_clock`, `no_reroll_same_day`).
3. **Override pressed after a wrong written answer**: pays $70 exactly once and does not count a second answer. Test in Task 3 (`override_reports_written_once`) and Task 1 (`override_pays_without_answer`).
4. **Double tap on a plot / balance changed in LEARN meanwhile**: one building, one charge, never a negative balance. Test in Task 4 (`spend_refuses_overdraft`); Task 10 re-reads the wallet before every spend and leaves placing mode before repainting.
5. **A save from a newer build or with junk lines** (out-of-range plot, unknown type, missing Campfire): the city still loads, bad lines dropped, Campfire restored. Test in Task 7 (`bad_lines_dropped_campfire_restored`, `newer_version_loads_readonly`).

---

## Stage 1

### Task 1: Wallet core

**Files:**
- Create: `src/apps_local/wallet/WalletCore.h`, `src/apps_local/wallet/WalletCore.cpp`
- Test: `host-tests/wallet/run.sh`, `host-tests/wallet/test_wallet.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace wallet {
  constexpr int kVersion = 1;
  constexpr size_t kMaxFileBytes = 2048;
  constexpr size_t kExtraBytes = 512;
  enum class Answer : uint8_t { Flip, Choice, TrueFalse, Written };
  constexpr int32_t kPay[4] = {10, 20, 20, 70};
  struct Wallet {
    int version = kVersion;
    int64_t balance = 0, earned = 0;
    int32_t todayDay = -1, earnedToday = 0;
    int32_t flip = 0, choice = 0, truefalse = 0, written = 0, answered = 0;
    int32_t studyDays = 0, lastStudyDay = -1, streakDays = 0;
    char extra[kExtraBytes] = {};  // unknown lines, verbatim, newline-terminated
  };
  bool parse(const char* text, size_t len, Wallet& out);   // false: bad header, out reset
  size_t write(const Wallet& w, char* buf, size_t cap);    // 0 if cap too small
  bool writable(const Wallet& w);                          // version <= kVersion
  int32_t dayNumber(int year, int month, int day);         // days since 1970-01-01
  void recordAnswer(Wallet& w, Answer a, bool correct, int32_t today);  // today < 0: clock unset
  void recordOverride(Wallet& w, int32_t today);           // a wrong Written now right
  bool spend(Wallet& w, int64_t amount);                   // false, unchanged, if amount > balance
  int64_t earnedOn(const Wallet& w, int32_t today);
  int32_t streakAsOf(const Wallet& w, int32_t today);      // 0 once a day is missed
  }
  ```
- File format: header line `WALLET 1`, then `key value` lines with keys `balance earned todayDay earnedToday flip choice truefalse written answered studyDays lastStudyDay streakDays`. Header `WALLET n` with n > 1 parses (known keys read) and sets `version = n`. A line without a trailing newline is dropped.

- [ ] **Step 1: Write the failing tests** in `test_wallet.cpp` (plain `main()` with a `CHECK` macro, as `host-tests/clock/test_clockstore.cpp`):
  - `pays_by_type`: fresh wallet, `recordAnswer` Flip/Choice/TrueFalse/Written correct on day 20000 → `balance == 120`, `earned == 120`, `flip==1 choice==1 truefalse==1 written==1`, `answered == 4`.
  - `wrong_pays_nothing_but_counts`: wrong Choice → `balance == 0`, `answered == 1`, `studyDays == 0`.
  - `study_days_and_streak`: right answers on days 100, 100, 101, 103 → `studyDays == 3`, `lastStudyDay == 103`, `streakDays == 1`; `streakAsOf(w,103)==1`, `streakAsOf(w,104)==1`, `streakAsOf(w,105)==0`. Days 100,101,102 → `streakDays == 3`.
  - `backward_day_ignored`: right on day 200 then day 150 → `studyDays == 1`, `lastStudyDay == 200`, `balance == 2 * kPay`.
  - `unset_clock_pays_without_days`: right Written with today `-1` → `balance == 70`, `studyDays == 0`, `earnedToday == 0`.
  - `earned_today_rolls`: 20 on day 5, 70 on day 6 → `earnedOn(w,6) == 70`, `earnedOn(w,5) == 0`.
  - `override_pays_without_answer`: wrong Written then `recordOverride` → `balance == 70`, `written == 1`, `answered == 1`.
  - `spend_refuses_overdraft`: balance 100, `spend(150)` false and balance 100; `spend(100)` true and balance 0.
  - `round_trip_preserves_unknown`: parse text containing `pets 3\n` → write → parse again: all fields equal, and the written text contains `pets 3\n`.
  - `torn_line_dropped`: `"WALLET 1\nbalance 500\nearned 9"` (no final newline) → `balance == 500`, `earned == 0`.
  - `bad_header`: `"NOPE\n"` → `parse` false, `balance == 0`.
  - `newer_version_not_writable`: `"WALLET 2\nbalance 40\n"` → parse true, `balance == 40`, `writable(w) == false`.
  - `day_number`: `dayNumber(1970,1,1)==0`, `dayNumber(2026,12,8)==20795`.

- [ ] **Step 2: Write `run.sh`** in the shape of `host-tests/learn/run.sh` (per-checkout `BUILD_DIR`, standard library only on the include path) and run it: `cd /home/dbwinger/dev/crossplay/.claude/worktrees/camp-to-empire && host-tests/wallet/run.sh` → compile failure (no `WalletCore.h`).
- [ ] **Step 3: Implement** `WalletCore.h/.cpp`. Line cursor parsing as `ClockStore.cpp`'s `Line`; `dayNumber` is the days-from-civil algorithm. A day counts as a new study day only when `today > lastStudyDay`; streak extends when `today == lastStudyDay + 1`, else restarts at 1.
- [ ] **Step 4: Run** `host-tests/wallet/run.sh` → all checks print ok, exit 0.
- [ ] **Step 5: `chmod +x host-tests/wallet/run.sh`** (`check.sh:706` discovers every executable `host-tests/*/run.sh`, and fails a `test_*.cpp` that `run.sh` never builds), then `./scripts_local/check.sh --tests` → verdict `host-green-device-skipped` or `green`.
- [ ] **Step 6: Commit** `feat(wallet): shared Money wallet core`.

### Task 2: Wallet store (device side)

**Files:**
- Create: `src/apps_local/wallet/WalletStore.h`, `src/apps_local/wallet/WalletStore.cpp`

**Interfaces:**
- Consumes: Task 1.
- Produces:
  ```cpp
  namespace walletstore {
  constexpr const char* kPath = "/.crosspoint/wallet.json";
  bool load(wallet::Wallet& out);        // missing: zeros, true. unreadable: renames to kPath + ".bad", zeros, false
  bool save(const wallet::Wallet& w);    // refuses (false, logged) when !wallet::writable(w)
  int32_t today();                       // local day number, or -1 if the clock reads before 2026
  }
  ```
  The `.json` name is kept from the spec so the card layout matches the design doc; the content is the Task 1 text format.

- [ ] **Step 1: Implement** with `HalStorage` (`openFileForRead`, buffer of `wallet::kMaxFileBytes` via `makeUniqueNoThrow`, atomic write as `LearnStore.cpp:39-56`). `today()` reads `time(nullptr)`, converts with `clockzone::toLocal(utc, zone, tm)` where `zone` comes from `clockzone::currentZone` (`src/apps_local/clock/ClockZone.h`), returns -1 when `tm_year + 1900 < 2026`, else `wallet::dayNumber`.
- [ ] **Step 2: Build** `cd /home/dbwinger/dev/crossplay/.claude/worktrees/camp-to-empire && ./scripts_local/check.sh` → verdict `green` (device builds included, since this is device code).
- [ ] **Step 3: Commit** `feat(wallet): load and save the wallet on the card`.

### Task 3: LEARN pays

**Files:**
- Modify: `src/apps_local/learn/LearnCore.h` (class `Study`, near line 239), `src/apps_local/learn/LearnCore.cpp:597-660` (`grade`, `overrideLast`)
- Modify: `src/apps_local/learn/LearnActivity.cpp:365,375,390,410,427` (the four `study.grade` calls and `study.overrideLast`), `LearnActivity.h`
- Modify: `host-tests/learn/run.sh` (no new sources needed), `host-tests/learn/test_learn.cpp`

**Interfaces:**
- Consumes: Task 1 (`wallet::Answer`, `recordAnswer`, `recordOverride`), Task 2.
- Produces (LearnCore stays wallet-free):
  ```cpp
  namespace learn {
  struct Answered { bool valid = false; QType type = QType::Choice; bool correct = false; bool override = false; };
  // in class Study:
  const Answered& lastAnswered() const;   // set by grade() and overrideLast(); valid=false initially
  }
  ```

- [ ] **Step 1: Failing tests** in `test_learn.cpp`, following its existing deck fixtures:
  - `grade_reports_type`: on a Flip question, `grade(true)` → `lastAnswered()` is `{valid, Flip, correct=true, override=false}`; on a Written question `grade(false)` → `{valid, Written, false, false}`.
  - `override_reports_written_once`: Written answered wrong, `overrideLast()` → `{valid, Written, true, override=true}`; a second `overrideLast()` leaves it unchanged (still one override).
- [ ] **Step 2: Run** `host-tests/learn/run.sh` → fails to compile (`lastAnswered`).
- [ ] **Step 3: Implement** `lastAnswered_` set at the end of `grade()` (using `item.type`) and in `overrideLast()` only past its `if (!overridable_) return;` guard.
- [ ] **Step 4: Run** `host-tests/learn/run.sh` → pass.
- [ ] **Step 5: Wire the activity.** Add `void LearnActivity::pay()`: `walletstore::load`, then for `lastAnswered()` call `wallet::recordOverride(w, walletstore::today())` if `override`, else `wallet::recordAnswer(w, toWallet(type), correct, walletstore::today())`, then `walletstore::save`. Call `pay()` right after each of the five call sites. `toWallet` maps `QType::Flip/Choice/TrueFalse/Written` one-to-one. Retyping (`submitTyped` while `retyping`) calls no `grade()` and so no `pay()`.
- [ ] **Step 6: Verify** `./scripts_local/check.sh` → `green`. Then in the simulator (`scripts_local/sim-shot.sh` with `CROSSPLAY_AUTOSTART=LEARN`, a seeded deck) answer one Choice right and read the tree's sim SD `/.crosspoint/wallet.json`: `balance 20`, `answered 1`.
- [ ] **Step 7: Commit** `feat(learn): pay Money into the wallet for right answers`.

### Task 4: Empire rules

**Files:**
- Create: `src/apps_local/empire/EmpireRules.h`, `src/apps_local/empire/EmpireRules.cpp`
- Test: `host-tests/empire/run.sh`, `host-tests/empire/test_rules.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace empire {
  enum class Type : uint8_t { Campfire, Hut, House, Farm, Market, Shop, Barracks, Restaurant, Library, Mine,
                              BusDepot, Harbor, ShippingBoat, TrainStation, Track, University, Airport, Count };
  enum class Level : uint8_t { Camp, Village, Town, City, Kingdom, Empire };
  enum class Site : uint8_t { Land, Coast, Water };
  struct Spec { Type type; const char* name; int32_t cost; int16_t pop; Level unlock;
                Type needs; uint8_t needCount; uint8_t limit; Site site; uint8_t footprint; };
  const Spec& spec(Type t);                 // constexpr table, values = spec's Buildings table
  bool offered(Type t);                     // Stage 1: false for Harbor, ShippingBoat, TrainStation, Track, University, Airport
  constexpr int kMapW = 24, kMapH = 18;     // provisional; Task 9's variants may change them
  constexpr int kMaxBuildings = kMapW * kMapH;
  struct Building { Type type; uint8_t kind; int16_t x, y; int32_t studyDaysAtBuild; bool damaged; };
  struct City {
    Building b[kMaxBuildings]; int count = 0;
    uint16_t shopDraws = 0, restaurantDraws = 0; uint8_t shopsFound = 0, restaurantsFound = 0;  // bitmasks of 8
    Level highest = Level::Camp; int16_t panX = 0, panY = 0; int32_t lastEventDay = -1; uint8_t achievements = 0;
  };
  void startCamp(City& c);                  // one Campfire at kCampfireX, kCampfireY
  int count(const City& c, Type t);         // damaged included
  int houseCapacity(const City& c);         // 12 / 16 / 20
  int population(const City& c, int32_t studyDaysNow);   // damaged contribute 0
  Level levelFor(int population);
  Level unlocked(City& c, int population);  // latches c.highest, returns it
  enum class Block : uint8_t { Ok, NotOffered, Locked, Needs, Limit, Money };
  struct Verdict { Block why; Level at; Type need; uint8_t needCount; int64_t short_; };
  Verdict canBuild(const City& c, Type t, int64_t balance, Level unlocked);
  int64_t repairCost(const City& c, Type t);
  uint8_t drawKind(uint8_t foundMask, uint16_t draws);   // 0..7, deterministic
  constexpr const char* kShopKinds[8] = {"Bakery","Cheese shop","Tailor","Blacksmith","Bookshop","Toy shop","Flower shop","Butcher"};
  constexpr const char* kRestaurantKinds[8] = {"Cafe","Pancake house","Creperie","Pizzeria","Fish & chips","Noodle bar","Ice cream parlor","Bistro"};
  enum Achievement : uint8_t { kFlashcards100 = 1, kStreak7 = 2, kEarned10k = 4, kFirstUniversity = 8 };
  uint8_t achievements(City& c, int32_t flip, int32_t streakDays, int64_t earned);   // latches into c.achievements
  }
  ```
  `kCampfireX = 11, kCampfireY = 7` live in `EmpireRules.h` beside the map size.

- [ ] **Step 1: Failing tests** (`test_rules.cpp`):
  - `start_camp`: `population == 2`, `levelFor(2) == Camp`.
  - `house_fills`: House built at `studyDaysAtBuild = 10`; population contribution at studyDays 10 → 1, 15 → 6, 40 → 12; with a BusDepot → 16 at 40; with a TrainStation too → 20.
  - `damaged_counts_zero_but_needs_count`: 2 Huts, one damaged → population 2 + 2; `canBuild(House)` not blocked by `Needs`.
  - `levels`: `levelFor` 14→Camp, 15→Village, 50→Town, 120→City, 400→Kingdom, 1000→Empire; `unlocked` keeps Town after population falls to 10.
  - `verdicts`: Shop with no Market → `Needs` (need Market, 1); Barracks at Camp → `Locked` at Village; second Library → `Limit`; Hut with balance 40 → `Money`, `short_ == 60`; University → `NotOffered` in Stage 1.
  - `repair_costs`: House 300; with a Mine 150; Mine itself damaged still halves to quarters.
  - `draw_kind_finds_all_first`: drawing 8 times while setting each result's bit yields 8 distinct kinds; with `foundMask == 0xFF` any kind 0..7.
  - `spend_refuses_overdraft` lives in Task 1; here `canBuild` with exact balance → `Ok`.
  - `achievements_latch`: streak 7 sets `kStreak7`; a later call with streak 0 keeps it.
- [ ] **Step 2: Run** `host-tests/empire/run.sh` (new; shape of `host-tests/clock/run.sh`, first block only) → compile failure.
- [ ] **Step 3: Implement.** `drawKind` picks the `(hash(draws) % missing)`-th missing kind (splitmix32 of `draws`), or `hash % 8` when none is missing.
- [ ] **Step 4: Run** → pass. `chmod +x host-tests/empire/run.sh`; every later `test_*.cpp` in this directory gets its own block in this `run.sh`.
- [ ] **Step 5: Commit** `feat(empire): building rules, levels and population`.

### Task 5: Empire map geometry

**Files:**
- Create: `src/apps_local/empire/EmpireMap.h`, `src/apps_local/empire/EmpireMap.cpp`
- Test: `host-tests/empire/test_map.cpp` (add a block to `run.sh`)

**Interfaces:**
- Consumes: Task 4.
- Produces:
  ```cpp
  namespace empire {
  Site siteAt(int x, int y);                              // rows kMapH-3.. are Water, row kMapH-4 Coast, else Land
  int occupantAt(const City& c, int x, int y);            // index into c.b or -1; honors 2x2 footprints
  bool fits(const City& c, Type t, int x, int y);         // in bounds, site matches spec.site, all footprint tiles free
  struct Iso { int halfW, halfH, originX, originY; };     // from Task 9's chosen variant
  void toScreen(const Iso& iso, int panX, int panY, int tx, int ty, int& sx, int& sy);   // tile's top vertex
  bool toTile(const Iso& iso, int panX, int panY, int sx, int sy, int& tx, int& ty);     // false off-map
  void clampPan(const Iso& iso, int viewW, int viewH, int16_t& panX, int16_t& panY);
  uint8_t trackShape(const City& c, int x, int y);        // bit 0 N, 1 E, 2 S, 3 W: neighbours that are Track or TrainStation
  }
  ```
  `toScreen` and `toTile` are the only projection: the activity draws and hit-tests through them (building-apps.md "Hit-testing must share geometry with drawing").

- [ ] **Step 1: Failing tests:** `site_rows` (Water/Coast/Land rows as above); `round_trip` (for every tile and pans (0,0),(37,-12): `toTile(toScreen(t)) == t` at the tile's center point `sy + halfH`); `occupant_2x2` (Airport at (3,3) occupies (4,4), not (5,3)); `fits_rules` (Hut on Water false, Harbor on Land false, Harbor on Coast true, ShippingBoat on Water true, overlap false); `clamp` (pan far past an edge comes back so the map still covers the view); `track_shape` (a straight N-S line gives 0b0101 in the middle tile).
- [ ] **Step 2: Run** → fail. **Step 3: Implement.** **Step 4: Run** → pass.
- [ ] **Step 5: Commit** `feat(empire): isometric map geometry`.

### Task 6: Events

**Files:**
- Create: `src/apps_local/empire/EmpireEvents.h`, `src/apps_local/empire/EmpireEvents.cpp`
- Test: `host-tests/empire/test_events.cpp`

**Interfaces:**
- Consumes: Task 4.
- Produces:
  ```cpp
  namespace empire {
  enum class Cause : uint8_t { Raid, Fire, Storm };
  struct Event { bool happened = false; Cause cause = Cause::Fire; int index = -1; };
  Event rollEvent(City& c, int32_t today);   // marks the building damaged and stamps c.lastEventDay
  }
  ```
  Order exactly as the spec: `today < 0` → nothing, no stamp; `today <= lastEventDay` → nothing; stamp; fewer than 3 buildings that are not Campfire or Track → nothing; chance `h1 % 4 == 0` (or `% 6` with Barracks); cause from `h2` over {Raid, Fire, Storm} or {Fire, Storm} with Barracks; candidates = undamaged, not Campfire, not Track, and ShippingBoat only when cause is Storm, ordered by (y, x); none → nothing; pick `h3 % n`. `h1..h3` are successive splitmix64 outputs seeded by `today`.

- [ ] **Step 1: Failing tests:** `no_event_with_unset_clock` (today -1: no stamp); `no_reroll_same_day` (two calls same day: second never happens, even after adding buildings in between); `needs_three` (2 huts: stamped, no event); `rate` (over days 1..4000 with 5 huts, hits between 850 and 1150; with Barracks between 550 and 800, and never `Raid`); `never_campfire_or_track`; `boats_only_by_storm`; `deterministic` (a fresh copy of the same city rolls identically for the same day).
- [ ] **Step 2-4:** run → fail; implement; run → pass.
- [ ] **Step 5: Commit** `feat(empire): daily damage events`.

### Task 7: Save file

**Files:**
- Create: `src/apps_local/empire/EmpireStore.h`, `src/apps_local/empire/EmpireStore.cpp`
- Test: `host-tests/empire/test_store.cpp`

**Interfaces:**
- Consumes: Task 4.
- Produces:
  ```cpp
  namespace empirestore {
  constexpr const char* kPath = "/.crosspoint/empire.sav";
  constexpr int kVersion = 1;
  constexpr size_t kMaxFileBytes = 24 * 1024;
  bool parse(const char* text, size_t len, empire::City& out, int& version);   // false: bad header -> startCamp
  size_t write(const empire::City& c, char* buf, size_t cap);
  }
  ```
  Format: `EMPIRE 1`, then `L <highest>`, `P <panX> <panY>`, `E <lastEventDay>`, `D <shopDraws> <restaurantDraws> <shopsFound> <restaurantsFound>`, `A <achievements>`, and one `B <type> <kind> <x> <y> <studyDaysAtBuild> <damaged>` per building. A line that is malformed, out of range, or overlaps an earlier building is dropped; a missing Campfire is restored by `startCamp`'s placement.

- [ ] **Step 1: Failing tests:** `round_trip` (city with 30 mixed buildings, one damaged, latched fields → identical after write/parse); `bad_lines_dropped_campfire_restored` (unknown type 99, x out of range, overlapping plot, no Campfire line → those dropped, Campfire present); `newer_version_loads_readonly` (`EMPIRE 2` parses, `version == 2`); `torn_last_line` dropped; `full_map_fits` (`kMaxBuildings` buildings write into `kMaxFileBytes`).
- [ ] **Step 2-4:** run → fail; implement; run → pass.
- [ ] **Step 5: Device glue** in `EmpireActivity` (Task 10) loads with `HalStorage` like `walletstore`; a newer version is played but never written (logged).
- [ ] **Step 6: Commit** `feat(empire): city save file`.

### Task 8: Line art, first set

**Files:**
- Create: `assets_local/empire/*.svg`, `assets_local/empire/README.md`, `tools_local/empire/empire.txt`, `tools_local/empire/gen_empire_art.sh`, generated `src/apps_local/empire/EmpireArt.h`
- Modify: `tools_local/toybox/icons.txt` + `src/apps_local/ui/ToyboxIcons.h` (shelf icon `icon_empire_32`, Lucide `castle`, spliced by hand per the warning at the top of `icons.txt`)

**Interfaces:**
- Produces: one `freeink::Icon` per sprite at the provisional size, named `art_<name>_<size>`: `campfire hut house farm market barracks library mine busdepot bus shop_a shop_b restaurant_a restaurant_b damage` plus 16 signs `sign_bakery ... sign_bistro`, and `water coast`. All on one shared `viewBox` per the avatar rule (`assets_local/avatar/README.md`), building base centered on the tile's diamond.

- [ ] **Step 1:** Copy `tools_local/avatar/gen_avatar.sh` to `tools_local/empire/gen_empire_art.sh`, pointing at `assets_local/empire`, `tools_local/empire/empire.txt`, `--sizes 64` (provisional tile width), output `src/apps_local/empire/EmpireArt.h`, same banner fix.
- [ ] **Step 2:** Draw the SVGs: black strokes on white, 2px-equivalent outlines, hatching as parallel lines (no grey fills, no gradients), isometric 2:1. Original drawings. `assets_local/empire/README.md` states the canvas, the diamond's position on it, and the stroke rules.
- [ ] **Step 3:** Run `./tools_local/empire/gen_empire_art.sh` → `wrote src/apps_local/empire/EmpireArt.h`. Compose a contact sheet of all sprites at 1:1 with `tools_local/compose_shots.py` (or render the header into a PNG) and look at it at device scale; nothing grey, every sign readable.
- [ ] **Step 4: Commit** `feat(empire): line art for Camp to Town`.

### Task 9: Screens and the three variants (owner checkpoint)

**Files:**
- Create: `src/apps_local/empire/EmpireScreens.h`, `src/apps_local/empire/EmpireScreens.cpp`
- Test: `host-tests/empire/test_screens.cpp` (block in `run.sh` like Clock's screens block)

**Interfaces:**
- Consumes: Tasks 4, 8.
- Produces (namespace `empireui`, free functions over models, as `ClockScreens.h`):
  ```cpp
  enum Action : freeink::ui::ActionId { kBuild = 1, kStats, kStudy, kBack, kRepair, kMove, kOk, kRowBase = 100 };
  struct CityModel { const char* title; int64_t money; int population; const char* level; const char* next; };
  void buildCity(toybox::Screen& s, const CityModel& m, freeink::ui::Rect& mapRect);   // chrome + Build/Stats/Study; returns the map's rect
  struct BuildRow { const char* name; const char* price; const char* gives; const char* reason; bool enabled; };
  struct BuildListModel { const BuildRow* rows; int count; int64_t money; };
  void buildBuildList(toybox::Screen& s, const BuildListModel& m);                       // row i -> kRowBase + i
  struct StatsModel { int64_t earned, today; int population, buildings, streak, answered;
                      uint8_t shopsFound, restaurantsFound, achievements; };
  void buildStats(toybox::Screen& s, const StatsModel& m);
  struct SheetModel { const char* name; const char* status; bool canRepair; const char* repairLabel; bool canMove; };
  void buildSheet(toybox::Screen& s, const SheetModel& m);
  struct NoticeModel { const char* headline; const char* body; };
  void buildNotice(toybox::Screen& s, const NoticeModel& m);
  ```

- [ ] **Step 1: Failing tests** against the fake target, as `host-tests/clock/test_clockscreens.cpp`: `city_has_three_actions` (kBuild, kStats, kStudy registered and tappable, no overflow); `build_list_disabled_rows_not_tappable` (a row with `enabled=false` registers no action and draws its reason); `stats_shows_collection` (text "Shops 5/8" and "Restaurants 3/8" drawn for masks with 5 and 3 bits); `sheet_repair_only_when_damaged`.
- [ ] **Step 2-4:** run → fail; implement; run → pass.
- [ ] **Step 5: Three variants** of the city screen (map size and pan control placement, stats strip position, tile size 48/64/80) and of the Build list, behind `-DEMPIRE_CITY_VARIANT` / `-DEMPIRE_BUILD_VARIANT` per `docs/building-apps.md` "Offer designs by rendering them". Seed the tree's sim SD with a wallet (`balance 2450`, `studyDays 21`) and an `empire.sav` of a city ~3 weeks in (huts, 4 houses, farm, market, 2 shops, a restaurant, one damaged house). Render each with `scripts_local/sim-shot.sh` (`CROSSPLAY_AUTOSTART="CAMP TO EMPIRE"`), compose side by side with `tools_local/compose_shots.py`.
- [ ] **Step 6: STOP and show the owner the two composed sheets.** Build the chosen ones, delete both macros in the same commit, and set `Iso`, `kMapW`, `kMapH` and the art size to the chosen values (re-run `gen_empire_art.sh` if the size changed; Task 5's tests must still pass).
- [ ] **Step 7: Commit** `feat(empire): city, build, stats and notice screens`.

### Task 10: The activity

**Files:**
- Create: `src/apps_local/empire/EmpireActivity.h`, `src/apps_local/empire/EmpireActivity.cpp`
- Modify: `src/apps_local/Shelf.cpp:62-88` (append `{"CAMP TO EMPIRE", &icon_empire_32, &EmpireActivity::create}` to `kGames`, after WORDLE, with the "Appended" comment style), `src/apps_local/Shelf.h` + `Shelf.cpp` (public `bool openByTitle(const char* title, GfxRenderer&, MappedInputManager&)` wrapping the file-local `findItemByTitle` at `Shelf.cpp:234` and `openItem`)

**Interfaces:**
- Consumes: Tasks 2, 4-9.
- Produces: `EmpireActivity::create(GfxRenderer&, MappedInputManager&)`. Modes: `City`, `BuildList`, `Placing`, `Moving`, `Sheet`, `Stats`, `Notice`.

- [ ] **Step 1: onEnter**: allocate `City` with `makeUniqueNoThrow` (LOG_ERR and leave on null), load the save (fresh `startCamp` if none), load the wallet, compute `today`, `rollEvent`; if it happened, or a shop/restaurant notice is pending, open `Notice`; latch `unlocked` and `achievements`; save if anything changed. The title is `"Broduudski's " + level name` from `c.highest`.
- [ ] **Step 2: City surface**: draw tiles back-to-front (by `x + y`, then `x`) through `toScreen`: water/coast art, roads as dotted lines between orthogonally adjacent non-Track buildings, buildings, `damage` overlay on damaged ones, shop/restaurant body plus its kind's sign, a bus on up to three road segments when a BusDepot stands. Pan arrows at the map edges.
- [ ] **Step 3: Input**: touch down records the start point (`wasScreenTouchPressed`), `wasScreenTouchDown` tracks the latest point, and on `wasScreenTouchReleased` a move over 24px pans by the delta (`clampPan`, one repaint); otherwise a `wasScreenTapped` inside `mapRect` goes through `toTile`. Buttons: Up/Down move the focus through tiles row-major in Placing/Moving, Left/Right pan, Confirm activates the focused tile. Tap and Confirm call the same `activateTile(x, y)`.
- [ ] **Step 4: Building and spending**: in `Placing`, `activateTile` on a tile that `fits` re-loads the wallet, re-checks `canBuild`, `wallet::spend`, `walletstore::save`, appends the building (Shop/Restaurant: `drawKind`, set bit, bump draws, queue "A <kind> opened!"), saves the city, returns to `City`. If the wallet save fails, the building is not added. Repair: same reload/spend/save order. Move: `fits` ignoring the building itself, then update x/y and save.
- [ ] **Step 5: Study**: `kStudy` calls `shelf::openByTitle("LEARN", ...)`; the save is already current.
- [ ] **Step 6: Verify in the simulator**: a scripted `sim-shot.sh` run on the seeded card that opens the game, builds a Hut on a tapped plot, pans once, opens Stats and backs out. Read the trace and the shots: balance dropped by 100 in `wallet.json`, the hut is in `empire.sav` at the tapped plot, no full-panel flash between steps (fast refresh in the trace), `toybox::reportOverflow` silent.
- [ ] **Step 7:** `./scripts_local/check.sh` → `green` (sticky builds).
- [ ] **Step 8: Commit** `feat(empire): CAMP TO EMPIRE on the Games shelf`.

### Task 11: Docs and the shelf's census

**Files:**
- Create: `docs/apps/empire.md` (shape of `docs/apps/learn.md`: what it is, files on the card, how Money is earned, a device checklist)
- Modify: `docs/apps/README.md`, `README.md` (app row and count), `docs/buttons.md` (census), `docs/apps/learn.md` (one paragraph: answers pay into the wallet), spec status line ("Stage 1 built")

- [ ] **Step 1:** Write the docs, following what the `feature/clock` commit d7903f0e touched for a new app.
- [ ] **Step 2:** `./scripts_local/check.sh --committed` after staging → read `CHECKSH-VERDICT`; `host-tests/docsclaims` and `host-tests/site` must pass.
- [ ] **Step 3: Commit** `docs(empire): app page, README row, button census`.
- [ ] **Step 4: Device checklist for the owner** (in `docs/apps/empire.md`): flash `-e sticky`; answer one LEARN question of each type and check the balance moves by 10/20/20/70; build, move, pan; set the date forward a day in CLOCK and reopen to see the event roll once.

---

## Stage 2

### Task 12: Coast, rails and the big buildings

**Files:**
- Modify: `EmpireRules.cpp` (`offered()` true for all), `assets_local/empire/` (harbor, cargo_ship, fishing_boat, trainstation, train, track_* by shape mask, university, airport, plane), `tools_local/empire/empire.txt`, `EmpireArt.h`, `EmpireActivity.cpp`, `host-tests/empire/test_rules.cpp`

**Interfaces:**
- Consumes: everything above. Shipping boat kind (0 cargo, 1 fishing) via `drawKind` over a 2-kind mask on its own counter, stored in `Building::kind`.

- [ ] **Step 1: Test** `stage2_offered`: University no longer `NotOffered`; Airport `Locked` at Kingdom before 400 population and `Needs` TrainStation after.
- [ ] **Step 2:** Draw and generate the art; tracks get one sprite per `trackShape` mask in use (straight N-S, E-W, four curves, T-junctions, cross, ends).
- [ ] **Step 3: Track mode**: choosing Train track keeps `Placing` open after each tile, showing the running cost in the header; each tap re-loads the wallet and spends $25; Back ends it.
- [ ] **Step 4: Vehicles**: the Harbor's moored boat on the nearest Water tile; a train on the Track tile touching the station (else at the platform); a plane on the Airport. Static.
- [ ] **Step 5: Verify** in the simulator with a seeded City-level card: place a harbor on the coast, a boat on water, lay five track tiles in a line from the station (shapes join), build the University. Then `./scripts_local/check.sh` → `green`.
- [ ] **Step 6: Commit** `feat(empire): harbor, boats, rails, university and airport`.

### Task 13: Stage 2 docs

- [ ] **Step 1:** Update `docs/apps/empire.md` and the spec status ("built"), add the Stage 2 items to the device checklist.
- [ ] **Step 2:** `./scripts_local/check.sh --committed` → verdict `green`.
- [ ] **Step 3: Commit** `docs(empire): stage 2`.
