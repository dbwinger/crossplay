# Camp to Empire: design

Status: built, Stages 1 and 2 (see docs/apps/empire.md); not yet run on a device. Branch `feature/camp-to-empire`, cut from
`personal` at e5dcb9e6 on the owner's instruction, not from `xteink` as
AGENTS.md's fork section would have it: the game needs LEARN to pay out, and
that change rides on the same branch. The consequence is that this branch
cannot be offered upstream on its own.

Source brief: the owner's "Camp to Empire" spec (PDF, not in the repo). Where
this document and the brief disagree, this document records what the owner
settled in conversation on 2026-12-08.

## Intent

A city-building game for the **reTerminal Sticky** whose only income is
studying. The owner's son studies Dutch and French in LEARN; every right answer
there pays Money, and Money buys buildings in a small black-and-white isometric
settlement, "Broduudski's Camp", that grows into an Empire over a couple of
months. The point is motivation: the city is a picture of how much he has
studied, so nothing in it may be earned by waiting or grinding the game itself.

Sessions are short (1-5 minutes: open, look, build or repair, leave). The
progression is long (weeks to months).

## Goals

- A new game, **CAMP TO EMPIRE**, in the Games folder of the shelf.
- **LEARN pays Money** into a wallet the game spends from.
- City screen: the isometric map, population, money, level, and three actions:
  Build, Stats, Study.
- **The player picks where each building goes** on a map larger than the
  screen, which he scrolls, with a coastline along one edge.
- Houses **fill up as he studies**: the city keeps growing on days he cannot
  afford to build.
- **Shops and restaurants of a random kind**, 8 of each to collect.
- A harbor with boats, an airport, buses and trains, barracks and a mine, each
  with a job beyond population, unlocked as the town levels up.
- **Events** (the brief's "combat"): occasional damage he pays to repair.
- Stats screen with the collection and four achievements.
- Line-art buildings in a woodcut / ink-sketch style: clean black outlines,
  light hatching, no grey, readable on e-paper.
- Saved on the SD card; survives sleep, power loss and firmware updates.

## Non-goals (this version)

- Food, Wood, Stone, Gold, Research, Happiness (the brief's future resources).
  The Farm's "hire workers for food" waits for Food.
- Positive events (Festival, Travelling Scholar, Population Boom): any Money
  they hand out would not come from study.
- Payment from the STUDY (Anki/FSRS) app. Only LEARN pays.
- A map that grows with level: it is one fixed size from the first day.
- Renaming the settlement.
- Animation of any kind. Boats, buses, trains and planes are drawn standing
  still.
- Decorations, level landmarks, a town newspaper and seasons (offered, not
  taken up; candidates for a later version).

## Anti-goals (failure even if it "works")

- Money that can be farmed without studying, or that disappears (a deck reset,
  a corrupt write, a firmware update).
- Losing the city.
- Anything in LEARN getting slower or flashier per answer than it is now.
- A punishment loop: events that destroy, take Money, or hit the Campfire.
- Grey, dithered or animated drawing that looks muddy on the panel.

## Approaches considered

**Sharing Money between LEARN and the game.**

1. *LEARN keeps an earnings ledger, the game keeps its own spending; balance =
   earned - spent.* One writer per file.
2. *One shared wallet file: LEARN adds, the game subtracts* (**chosen by the
   owner**). Simplest to reason about as a player and as a reader of the SD
   card. Two apps write the same file, so its format is a contract between
   them and both must write it atomically. Only one activity runs at a time on
   this firmware, so the writes never interleave.
3. *Derive Money from LEARN's existing progress files.* Ruled out: they do not
   record which question type was answered, and they reset when a deck is
   restarted, so Money would vanish.

**Drawing the buildings.**

1. *SVG line art converted to 1-bit bitmaps by the existing pipeline*
   (**chosen**): the PLAYER avatar route, `assets_local/avatar/` ->
   `tools_local/avatar/gen_avatar.sh` (the SDK's `gen_icons.py`) -> a generated
   header. Hatching and outlines are easy to draw and to adjust later.
2. *Drawn in code with `drawLine` / `fillPolygon`.* No asset files, but every
   hatch stroke hand-placed in C++ and every adjustment a code change.

## The wallet (shared contract)

One JSON file, `/.crosspoint/wallet.json`, written atomically (write `.tmp`,
then `Storage.replaceFile`, as `LearnStore.cpp:39-56` does). A missing file
means all zeros. An unreadable file is logged and treated as all zeros **without
being overwritten** until a write would be needed, and then it is first renamed
to `wallet.json.bad` so the evidence survives.

Fields (all integers):

| Field | Written by | Meaning |
|---|---|---|
| `v` | both | format version, 1 |
| `balance` | both | spendable Money |
| `earned` | LEARN | lifetime Money earned |
| `todayDay`, `earnedToday` | LEARN | local day number and Money earned on it |
| `flip`, `choice`, `truefalse`, `written` | LEARN | lifetime right answers by type |
| `answered` | LEARN | lifetime questions answered, right or wrong |
| `studyDays` | LEARN | count of distinct days with at least one right answer |
| `lastStudyDay` | LEARN | day number of the most recent such day |
| `streakDays` | LEARN | consecutive study days ending at `lastStudyDay` |

A "day number" is days since 1970-01-01 in the device's local zone
(`ClockZone` already converts). If the clock has never been set (year before
2026), the day-based fields are left untouched; Money is still paid. Only a day
**later** than `lastStudyDay` counts as a new study day, so a clock that is
reset or moved backward can never lower `studyDays` or break the streak; a day
exactly one after `lastStudyDay` extends the streak, any larger gap restarts it
at 1. *(Builder's call, settled in review.)*

Each writer reads the file fresh, edits it as a JSON document in place
(changing only its own fields, so keys it does not know survive; the game only
ever lowers `balance`), and writes it back. A file whose `v` is greater than
the version an app knows is read but never written by that app. Neither app
caches the wallet across activity exits.

### What LEARN pays

| Answered right | Pays |
|---|---|
| Flip card, "got it" | $10 |
| Multiple choice | $20 |
| True or false | $20 |
| Written | $70 |

Payouts are decided in `learn::Study`, which stays freestanding and
host-tested: `grade()` (`LearnCore.cpp:597`) and `overrideLast()`
(`LearnCore.cpp:633`, a wrong written answer overridden as right, which pays
$70 then) record what the last answer earned (type and amount), and
`LearnActivity` applies that to the wallet where it already saves progress after
an answer: one more small atomic write, no extra screen refresh. A flip card
answered "still learning" pays nothing; retyping a written answer
(`gradeTyped` while retyping) calls no `grade()` and pays nothing. `answered`
counts every graded answer. *(Where the code sits is the builder's call,
settled in review.)*

**Every right answer pays, with no cap** (owner's decision): a re-asked card
after a miss, a restarted deck and self-graded flip cards all pay again. He is
trusted; the game does not police studying.

## The game

### Starting state

"Broduudski's Camp": one Campfire, population 2, the wallet as it stands (so
anything he earned before the game existed is already spendable).

### Buildings

Buildings unlock by level (the brief's "larger cities unlock new building
categories"). "Needs" counts buildings standing, damaged ones included.

| Unlocks at | Building | Cost | Population | Also | Needs | Limit |
|---|---|---|---|---|---|---|
| Camp | Campfire | (start) | 2 | | | 1, never damaged |
| Camp | Hut | $100 | 2 | | | |
| Camp | House | $600 | 1, +1 per study day, up to its capacity | | 2 Huts | |
| Village | Farm | $600 | 4 | | 3 Houses | |
| Village | Market | $700 | 6 | | 1 Farm | |
| Village | Shop | $400 | 3 | a random kind | 1 Market | |
| Village | Barracks | $1,200 | 6 | raiders stop coming | | 1 |
| Town | Restaurant | $800 | 5 | a random kind | 1 Farm | |
| Town | Library | $1,000 | 10 | | | 1 |
| Town | Mine | $1,500 | 8 | repairs cost a quarter of the price | | 1 |
| Town | Bus depot | $1,500 | 0 | House capacity 16; buses on the roads | | 1 |
| City | Harbor | $2,500 | 15 | coast plots only; one boat moored beside it | | 1 |
| City | Shipping boat | $800 | 4 | placed on a water tile | Harbor | 8 |
| City | Train station | $4,000 | 0 | House capacity 20; a train at the platform | Bus depot | 1 |
| City | Train track | $25 a tile | 0 | placed tile by tile; a train runs on the line | Train station | |
| City | University | $10,000 | 300 | | Library | 1 |
| Kingdom | Airport | $25,000 | 100 | a 2x2 block; planes on the runway | Train station | 1 |

The level reached is a **high-water mark** latched in the save: damage can lower
population below a threshold, but never re-locks what was unlocked.

**Houses.** A House stores the wallet's `studyDays` when it was built; its
population is `min(capacity, 1 + studyDays_now - studyDays_at_build)`, where
capacity is 12, 16 with a Bus depot standing, 20 with a Train station standing.
A House built months ago therefore jumps straight to the new capacity when the
depot opens, which is the point.

**Shops and restaurants.** Each one built opens as a kind drawn at random from
the kinds he does not have yet; once he has all eight, any kind may repeat.

- Shops: bakery, cheese shop, tailor, blacksmith, bookshop, toy shop, flower
  shop, butcher.
- Restaurants: cafe, pancake house, creperie, pizzeria, fish & chips, noodle
  bar, ice cream parlor, bistro. (The pancake house and creperie nod to the
  Dutch and French he studies.)

The draw is seeded from the save (for example a counter of draws made) so it is
testable and cannot be rerolled by backing out; the kind is fixed the moment
the building is placed and shown with a one-line notice ("A cheese shop opened!").

**Shipping boats** are bought one at a time and placed on a water tile of his
choosing (one boat per tile, never on land). Each is a cargo ship or a fishing
boat at random, for the look only.

**Train tracks** are bought and laid a tile at a time on free land plots. Track
mode stays open after each tile so he can lay a line in a row of taps, and
shows the running cost; Back ends it. Each tile's drawing (straight, curve,
junction, end) follows from its neighbors, so he never chooses a piece. A
track tile can be moved like a building; there is no demolish here either.
A **train** is drawn standing on the line connected to the Train station (at
the platform if no track touches it). Tracks give no population: they are for
building the town he wants.

**Buses, trains, planes** are static drawings, not animated: the Bus depot puts
a bus on a few road tiles, the Train station has a train as above, the Airport
a plane on its runway. Where exactly they sit is the builder's call.

### Levels

By population, shown on the city screen and in the name ("Broduudski's
Village"): Camp 0, Village 15, Town 50, City 120, Kingdom 400, Empire 1000.
Empire is a few months of steady study away. Levels unlock buildings (table
above) and change the name.

### The map and building

A fixed isometric grid **larger than the screen** (about three screens' worth;
the three-variant render decides tile size, grid size and orientation), with a
**coastline along one edge**: a strip of water and a row of coast plots, which
are the only plots a Harbor may use. Water takes only shipping boats. The Campfire
sits on a fixed plot near the middle, and the map opens centered on it.

**Scrolling**: a swipe pans the map, and arrows at its edges pan it by a fixed
step for the buttons. Each pan is one fast e-paper refresh; nothing scrolls
continuously. The view's position is kept in the save so the city opens where
he left it.

**Roads** are drawn automatically between neighboring buildings (the builder
picks the rule), not built; they carry the buses.

Flow:

1. **Build** opens the list: name, price, what it gives. Rows he cannot afford,
   has not unlocked, or has hit the limit of are shown with the reason ("needs
   2 huts", "$420 more", "unlocks at Town", "built").
2. Choosing a row puts the map in **placing mode**: plots the building may use
   are drawn as dotted diamonds (the Airport shows 2x2 blocks), one is
   focused; he can still pan.
3. Tapping a free plot (or moving the focus with the buttons and pressing
   Confirm: one activation path) builds there, pays from the wallet, saves, and
   returns to the city screen. Back cancels.

Tapping one of his own buildings offers **Move** (free: the same placing mode,
the building keeps its kind, damage and House count) and, if damaged,
**Repair**. There is no demolish. *(Move is the designer's proposal, pending
the owner's review of this document.)*

### Events

When the game opens on a **new day** (clock set) and he has **at least three
buildings besides the Campfire**, it rolls once: a 1-in-4 chance that raiders,
a fire or a storm damaged **one building** chosen at random (never the
Campfire, never one already damaged). With **Barracks** standing, raiders are
out of the draw and the chance drops to 1-in-6 (fire and storm only). He sees a
one-screen notice saying what happened to which building, and the city screen
thereafter draws that building with a damage overlay.

The day is stamped as rolled the moment the game opens on it, hit or miss, so
reopening or building first cannot reroll it. The pick uses the same day seed
over the eligible buildings ordered by plot. If every eligible building is
already damaged, nothing happens that day. With the clock unset, no event ever
rolls. *(Builder's calls, settled in review.)*

Track tiles are never damaged and do not count toward the three buildings;
shipping boats count and can be hit, by storms only.

A damaged building contributes **no population** until repaired. A House keeps
filling while damaged. Tapping a damaged building offers **Repair for half its
cost**, or **a quarter with the Mine standing** (a damaged Mine still counts).
Nothing is destroyed, no Money is taken, there is at most one event per day,
and several damaged buildings can be outstanding at once.

### Stats

Total $ earned, $ today, population, buildings built, study-day streak,
questions answered; the collection ("Shops 5/8, Restaurants 3/8", with the
kinds found named); and the achievements as badges, each lit once reached:

- 100 Flashcards (wallet `flip` >= 100)
- 7-Day Streak (`streakDays` >= 7 at any time; latched in the game's save)
- $10,000 Earned (`earned` >= 10000)
- First University

### Study

Opens LEARN through the shelf. `findItemByTitle` (`Shelf.cpp:234`) is
file-local today, so this needs a small public `shelf::openByTitle()` beside
`openItem` (`Shelf.h:101`). Leaving LEARN returns to its
own folder as it does today; returning straight into the game is not required,
and the game re-reads the wallet whenever it is opened from Games.

### Save file

`/.crosspoint/empire.sav`, JSON, atomic like the wallet, with a version field:
the buildings (type, kind, plot, `studyDaysAtBuild`, damaged), the shop and
restaurant draw counters, the highest level reached, the map view position, the
last day an event was rolled, and latched achievements. A missing file is a fresh camp. An
unreadable one is renamed `.bad` and the game starts fresh, logging it.

## Look

Black on white line art, isometric, in the mood of woodcuts, newspaper
engravings and hand-drawn city maps: clean outlines, light hatching for shade,
no grey. One SVG per building plus one damage overlay (cracks, scorch, a
broken roof line) composited on top. Shops share two or three building bodies,
restaurants likewise, and each kind adds its own sign and awning (a loaf, a
wheel of cheese, scissors, an anvil, a cup...), which keeps 16 kinds to a
manageable amount of drawing. Water and coast tiles, roads, and the boat, bus,
train and plane are their own small drawings. All of it lives in
`assets_local/empire/`, generated into a
header by `tools_local/empire/gen_empire_art.sh` on the avatar pattern. All
buildings share one canvas so they sit on the plot grid without per-sprite
offsets; the University may span more than one plot's height but sits on one
plot. Original drawings, not copied from any existing game.

Chrome (header, Build list, Stats, dialogs) is FreeInkUI through Toybox, per
`docs/building-apps.md` section 2; only the map is hand-drawn. The city screen
and the Build list each go through the three rendered variants the repo
requires before the winner is built, on a seeded SD card (a city a few weeks
in, one damaged building).

## Constraints

- ESP32-S3 with PSRAM, but the fork's heap and single-framebuffer rules apply
  (AGENTS.md "Resource Protocol"). The sprite sheet is flash-resident.
- Fast refresh for in-game changes (building, repairing, moving focus); no
  full-panel flash per action.
- Host-testable core: the economy (costs, prerequisites, population, levels,
  events, wallet arithmetic, save round trip) lives in freestanding code with a
  `host-tests/empire/` suite, as LEARN and Clock do. LEARN's payout gets tests
  in `host-tests/learn/`.
- Event randomness is seeded from the day number, so a given day's roll is
  reproducible in tests and cannot be rerolled by reopening the game.
- `./scripts_local/check.sh` green, `-e sticky` builds.
- Merging into `personal` follows AGENTS.md's fork section: the README count,
  site card and buttons census go in the merge commit, not this branch.

## Left to the builder

- Grid dimensions, tile size, orientation and pan step (from the variants),
  and which edge the coast runs along.
- The road-drawing rule and where vehicles sit.
- The exact wording of event notices and of the Build list's reasons.
- Which building an event picks when several qualify (uniform is fine).
- Whether Stats is its own screen or a sheet over the city.
- The wallet's code home (a small shared module both apps include, e.g.
  `src/apps_local/wallet/`), and its API.
- How the Sticky's three buttons map to moving focus across the plot grid.
  Touch is the primary way to place on the Sticky; the buttons only need to
  make placing possible, not quick.
- A `docs/apps/empire.md` page in the shape of `docs/apps/learn.md`.
