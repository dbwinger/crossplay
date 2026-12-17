# Camp to Empire

A city-building game in the Games folder whose only income is studying. Every
right answer in LEARN pays Money into a wallet; the game spends it on
buildings in a black-and-white isometric settlement, Broduudski's Camp, that
grows into an Empire over a couple of months. Nothing in it can be earned by
waiting or by playing the game itself.

Design: [`docs/superpowers/specs/2026-12-08-camp-to-empire-design.md`](../superpowers/specs/2026-12-08-camp-to-empire-design.md).
How it was built: [`docs/superpowers/plans/2026-12-08-camp-to-empire.md`](../superpowers/plans/2026-12-08-camp-to-empire.md).

## Money

LEARN pays as each answer is graded, and the balance is on the city screen the
next time the game opens.

| Answered right | Pays |
| --- | --- |
| Flip card, "got it" | $10 |
| Multiple choice | $20 |
| True or false | $20 |
| Written (or a wrong one overridden with I WAS RIGHT) | $70 |
| A daily task ticked in CALENDAR | $50 |
| Every daily task ticked in a day, in CALENDAR | $70 more |
| A one-off task ticked in CALENDAR | $50 |

Every right answer pays, with no cap: a card asked again after a miss, a
restarted deck, a flip card he grades himself. A CALENDAR task pays once a
day (a one-off task once ever), however often it is ticked; see
[`calendar.md`](calendar.md). No calendar task is a study day. A **study day**
is a day with at least one right answer; houses fill and the streak counts by
study days.

## Playing

- **The city** fills the left of the landscape screen, with the people, the
  level and BUILD / STATS / STUDY in a column on the right. It scrolls: swipe,
  or the arrows on the map's edges, or the side keys. It opens where it was
  left. Roads run along the front of buildings wherever the plot in front is
  empty; with a Bus depot, buses stand on them.
- **BUILD** lists all sixteen buildings, ten to a page (MORE turns it), each
  with its picture, its price and what it gives. One that
  cannot be built yet says why (`NEEDS 2 HUTS`, `AT TOWN`, `$420 MORE`, `BUILT`).
  Choosing one dots every plot it fits; tap one to build there. With the
  buttons, Up and Down walk the plots and Confirm builds.
- **A building, tapped**, says what it does or how full it is, and offers MOVE
  (free) and, when damaged, REPAIR. Nothing can be demolished.
- **STATS**: money earned in all and today, people, buildings, the study-day
  streak, questions answered, the shops and restaurants found, and four badges.
- **STUDY** opens LEARN.

Buildings unlock as the town grows: Village at 15 people, Town at 50, City at
120, Kingdom at 400, Empire at 1000. A house starts with one person and gains one
every study day, up to 12 (16 with a Bus depot, 20 with a Train station). A
**Shop** or **Restaurant** opens as a kind you have not found yet, eight of
each, until all sixteen are found.

**The coast and the rails.** A Harbor goes on the coast row, with a boat moored
in front of it; Shipping boats go on the water, a cargo ship or a fishing boat.
Train tracks are laid a tile at a time: placing stays open after each one, so a
line is a row of taps, and each piece draws itself straight, curved or joined
from its neighbors. A train stands on the rails beside the station. The
Airport takes a 2x2 block, plane on the runway.

**Events.** On the first open of a day, once there are three buildings besides
the campfire, there is a one in four chance that raiders, a fire or a storm
damaged one building (one in six, and no raiders, with Barracks). A damaged
building houses nobody until it is repaired for half its price, a quarter with
a Mine. Nothing is destroyed and no Money is taken; the campfire is never hit.
With the clock unset, Money is still paid but days, streaks and events stand
still.

## On the card

```
/.crosspoint/wallet.json      the Money: LEARN adds, the game subtracts
/.crosspoint/wallet.json.bad  a wallet that could not be read, set aside
/.crosspoint/empire.sav       the city
```

Both are line-based text (`WALLET 1` / `EMPIRE 1` headers), written
atomically, and fail open: a damaged line is dropped, not the file. A wallet
line this version does not know is kept and written back. A file from a newer
version is read but never written.

## The code

| | |
| --- | --- |
| `src/apps_local/wallet/` | The wallet both apps share: `WalletCore` (format and rules, host-tested) and `WalletStore` (the card, the clock). |
| `src/apps_local/empire/EmpireRules` | Buildings, prices, unlocks, population, levels, repair costs, kinds, badges. |
| `EmpireMap` | The grid, coast and water, what fits where, the one isometric projection drawing and tapping share. |
| `EmpireEvents` | The daily roll, seeded by the day so it cannot be rerolled. |
| `EmpireStore` | The save format. |
| `EmpireScreens`, `EmpireView` | The chrome screens, and the map drawn through a FreeInkUI target. |
| `EmpireSprites`, `EmpireArt.h` | Which drawing is which building; the drawings, generated. |
| `EmpireActivity` | Loading, saving, input. |

The drawings are written by `tools_local/empire/draw_empire_svgs.py` into
`assets_local/empire/` and packed by `tools_local/empire/gen_empire_art.sh`;
[`assets_local/empire/README.md`](../../assets_local/empire/README.md) has the
rules they follow. `host-tests/wallet` and `host-tests/empire` are the suites.

## On a device

Not yet run on a Sticky. To check one:

1. Flash `pio run -e sticky -t upload`.
2. In LEARN, answer one question of each kind right; open the game and check
   the balance rose by 10, 20, 20 and 70.
3. Build a hut on a tapped plot, pan, move it, open Stats. At City, lay a few
   track tiles from the station and check they join.
4. In CLOCK, set the date a day forward and reopen the game: at most one event,
   and reopening the same day rolls nothing.
