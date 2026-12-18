# Lichess

Real-time chess on [lichess.org](https://lichess.org) against whoever Lichess
pairs you with, through Lichess's Board API. Games are rapid or classical:
10+0, 10+5, 15+10 or 30+0, rated or casual. On the Games shelf after
BLOCKFALL. It needs Wi-Fi the whole time; nothing in it works offline.

Design: [`docs/superpowers/specs/2026-12-18-lichess-design.md`](../superpowers/specs/2026-12-18-lichess-design.md).

## Signing in

Lichess has no sign-in flow a device without a browser can use, so LICHESS
takes a personal API token, typed once on the on-screen keyboard:

1. On lichess.org, open **Preferences**, then **API access tokens**, then
   **New token**. This link opens that page with the right box already
   ticked:
   <https://lichess.org/account/oauth/token/create?scopes[]=board:play&description=CrossPlay>
2. Tick **Play games with the board API** (`board:play`), and nothing else.
3. Create it, and type it into LICHESS. It starts `lip_`.

LICHESS checks it once with `GET /api/account` and keeps it, with your
username, the time control and the rated switch, in
`/.crosspoint/lichess.json` on the SD card. **FORGET TOKEN** on the menu
removes the token and keeps the rest. The token is never written to the log.
Anyone holding the card can read it, so revoke it on lichess.org if the card
goes missing.

## Playing

- **Menu:** pick a time control and RATED or CASUAL, then PLAY. RESUME
  appears when a real-time game is still running on your account, and opening
  the app goes straight back into one.
- **Looking for an opponent:** CANCEL, or Back, stops looking. A match that
  lands just as you cancel is still entered.
- **The game:** tap one of your pieces, then where it goes. A pawn reaching
  the last rank asks QUEEN, ROOK, BISHOP or KNIGHT, and BACK takes the move
  back. Your clock is the bottom one. RESIGN (it asks first), OFFER DRAW, ACCEPT or DECLINE a draw you are offered, ABORT
  before the first moves, and CLAIM WIN once an opponent who left has been
  gone long enough. Back asks before leaving; leaving does not resign, and
  your clock keeps running.
- **Result:** who won and how, with the final position. NEW GAME seeks again
  with the same settings.

There is no chat, no takeback (an offer from the other side times out), no
correspondence, no variants and no blitz or bullet: the Board API refuses to
seek those. Engine help is against Lichess's rules, and this app has none.

## How it talks to Lichess

`lichess::Stream` (`LichessStream.cpp`) runs two FreeRTOS workers on PSRAM
stacks so the main loop never waits on the network:

- the **stream worker** holds the one long request: a seek
  (`POST /api/board/seek`), or the game's NDJSON stream
  (`GET /api/board/game/stream/{id}`). A dropped game stream reconnects after
  1 s, 2 s, 5 s, then every 10 s, and the board says RECONNECTING meanwhile.
- the **command worker** sends moves and the game's actions, and fetches the
  games list (`/api/account/playing`) and the account.

A seek's stream ends the same way whether it found a game or expired, so the
app notes the games already running before it seeks, and afterwards looks for
a new standard rapid or classical one (three tries, a second apart).

TLS is pinned to the roots in `study::kBridgeCaRoots`: lichess.org's
certificate comes from Google Trust Services (WE1, under GTS Root R4). On the
Sticky, wolfSSL allocates from PSRAM (`useWolfsslPsramAllocators()`, now on
for the Sticky as well as the Picco), and each connection logs free internal
heap and its largest block as it opens.

## Tests

`host-tests/lichess/run.sh` checks the core (NDJSON line splitting, every
event Lichess sends, replaying moves including both spellings of castling,
clocks, results, the seek verdict, the saved preferences) and every screen,
against the real font cuts. The network workers and the activity are not
host-tested: they need a device and Lichess.

In the simulator there is no TLS, so LICHESS draws its screens from
`/.crosspoint/lichess-demo.ndjson` if that file exists, played as the game
stream; `CROSSPLAY_LICHESS_DEMO_LINES=N` plays its first N lines.

## Checklist on the device

- Sign in with a real token; a wrong one says Lichess did not accept it.
- Play a casual 10+0 to the end; resign one; take a draw offer.
- Pull Wi-Fi mid-game and watch it reconnect and resume.
- Promote a pawn, castle both ways, and take en passant.
- Back out of a game, reopen LICHESS, and land back in it.
- Because the PSRAM allocator change is Sticky-wide: one Instapaper sync and
  one Hacker News load still work.
