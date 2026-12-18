# LICHESS: live rapid games on lichess.org from the Sticky

Status: design, awaiting approval (2026-12-18). Branch `feature/lichess`, cut
from `personal`.

## Intent

Daryl wants to play real games on Lichess from the reTerminal Sticky: sit down,
let Lichess pair him with a stranger, and play a game of about ten minutes a
side on the e-paper screen, as himself, on his own account. It is a new app,
LICHESS, on the shelf next to CHESS.

What success looks like: open LICHESS, tap PLAY, get paired within a minute or
so, play a whole 10+0 game by tapping pieces, and see the result. Opponent
moves show up in about a second, and the clocks never lie.

## Goals

- Seek a real-time game through the Lichess Board API and play it to the end.
- Time controls 10+0, 10+5, 15+10 and 30+0, with the last one remembered.
- Rated by default, with a switch for casual. Lichess picks the color, and the
  opponent's rating is left open (both are the API's own advice).
- Moves are entered the way CHESS takes them: tap a piece, then tap a square.
  Only legal moves are sent.
- Both clocks on screen. The clock of the side to move counts down once a
  second.
- In the game: RESIGN, OFFER DRAW, ACCEPT/DECLINE a draw the opponent offers,
  ABORT before the first move, CLAIM WIN when the opponent has left and Lichess
  allows it.
- Resume: opening LICHESS while a real-time game is still running on the
  account goes back into that game. The same happens after Wi-Fi drops.
- Sign-in with a Lichess personal token typed once on the on-screen keyboard,
  kept on the SD card, with a menu item to forget it.

## Non-goals

- Correspondence (daily) games, challenges to a named player, games against the
  Lichess AI, puzzles, TV, or spectating. The API has all of these; none is in
  this version.
- Chat (in either room) and takebacks. Incoming `chatLine` events are dropped,
  and incoming takeback proposals are ignored, so Lichess declines them when
  they time out.
- Variants. Seeks are standard chess. A non-standard game found on resume is
  not entered; the app says so.
- Blitz and bullet. The Board API refuses them for seeks anyway.
- A Bluetooth keyboard. Its radio is stopped whenever Wi-Fi is on
  (`docs/apps/hw-keyboard.md`), and the whole app runs on Wi-Fi.
- OAuth sign-in. Lichess has no device-code flow, only browser-redirect PKCE.

## Anti-goals

- **No engine help of any kind.** Lichess forbids it for the Board API. The
  app never runs `chess::search`, shows no evaluation, no hint and no best move,
  and does not include `ChessEngine.cpp` in its build.
- **The token never travels without a verified certificate.** It can play on
  Daryl's account. Every request to lichess.org is made with a pinned CA root,
  never `setInsecure()`. That rules out `HttpDownloader` and `pluginhttp` as
  they stand: both call `setInsecure()`.
- **Never send an illegal or stale move.** A move is sent only if it is legal in
  the position the app last heard from Lichess.
- **Do not change CHESS.** It is Mario's app and merges in from his trunk. Read
  from it and reuse its freestanding parts; do not edit its files.
- No frozen screen. Nothing blocking runs on the main loop for more than a moment
  (`docs/building-apps.md`, "Slow work goes off the render path").

## Constraints

- **Hardware:** Sticky, ESP32-S3 with 8MB PSRAM, 800x480 e-paper with GT911
  touch, keys Up, Down and Confirm/Power. Design for touch: Confirm only
  aliases a tap (`docs/buttons.md`). A partial refresh takes ~0.3 s; there is no
  windowed refresh, so every repaint is a whole-buffer fast refresh.
- **Internal RAM:** the boot log already shows the BLE HID start skipped for
  low internal heap. On the Sticky, wolfSSL's small handshake allocations land
  in internal DRAM, because `useWolfsslPsramAllocators()` runs on the Picco only
  (`src/main.cpp:806`). A game holds two TLS connections at once (see below).
- **Time controls and the Board API:** seeks are limited to rapid, classical
  and correspondence. Lichess classes a game by initial time plus 40 times the
  increment: under 1,500 seconds is rapid, and 1,500 or more is classical. So
  10+0 (600 s), 10+5 (800 s) and 15+10 (1,300 s) are rapid, and 30+0 is
  classical. All four are allowed.
- **Lichess Board API** (spec: `github.com/lichess-org/api`,
  `doc/specs/lichess-api.yaml`; lichess.org itself refuses automated fetches of
  its docs):
  - Token scope `board:play`. Personal tokens come from
    `https://lichess.org/account/oauth/token/create?scopes[]=board:play&description=CrossPlay`.
  - `POST /api/board/seek` (form: `rated`, `time` in minutes, `increment` in
    seconds). For a real-time seek the response is a stream of empty keep-alive
    lines. The seek lives while that connection is open; the server closes it
    when the seek is accepted or expires, and sends nothing to say which.
  - `GET /api/account/playing` returns `nowPlaying[]` with `gameId`, `fullId`,
    `color`, `fen`, `isMyTurn`, `lastMove`, `speed`, `variant`, `opponent` and
    `secondsLeft`.
  - `GET /api/board/game/stream/{gameId}` is NDJSON. The first line is
    `gameFull` (players, clock, `initialFen`, `state`). Then `gameState` lines
    carry `moves` (all moves so far, UCI, space-separated), `wtime`, `btime`,
    `winc`, `binc` in milliseconds, `status`, `winner`, `wdraw`/`bdraw`, and
    `expiration`. `opponentGone` carries `gone` and `claimWinInSeconds`, and
    `chatLine` carries chat. The server closes the stream when the game ends.
  - `POST /api/board/game/{id}/move/{uci}`, `/resign`, `/abort`,
    `/draw/{yes|no}`, `/claim-victory`.
  - UCI castling may arrive king-to-rook (`e1h1`) as well as `e1g1`, and the
    parser accepts both.
  - Lichess asks clients to make one request at a time where they can, and to
    wait a full minute after a 429.
- **Fork rules:** user-facing text through `tr()` in
  `lib/I18n/translations/english.yaml`; three rendered layout variants of each
  new screen compared before one is kept (`CLAUDE.md`, "Three variants");
  freestanding rules and screens, a thin activity (`docs/shelf.md`, "Adding a
  game or an app"); no bare `new`; no `std::string` in hot paths; no commit
  trailer naming Claude.

## Approaches

Three were considered. Daryl picked **A**.

- **A. A separate LICHESS app (picked).** It lives in `src/apps_local/lichess/`,
  reuses CHESS's freestanding rules (`ChessCore`) and piece art
  (`ChessPieces.h`), and has its own small TLS client with Lichess's CA roots.
  A background task reads the game stream, and moves go out on a second short
  connection. Cost: one more shelf row, plus some board-drawing code copied
  rather than shared, because CHESS's board drawing lives inside
  `ChessActivity`.
- **B. An "Online" mode inside CHESS.** One shelf row and a shared board, but
  network state, a background task and sign-in would go into Mario's
  1,300-line `ChessActivity.cpp`, which merges in from his trunk. Every sync
  would risk a conflict, and offline chess could regress. Rejected.
- **C. Poll instead of stream.** Read `/api/account/playing` every second or two
  and send moves on the same connection, so only one TLS session is ever open.
  It only gives our own `secondsLeft`, its `lastMove` can miss a move between
  polls, and polling every second goes against Lichess's rate guidance.
  Rejected for the game itself; it is still used once to find the game a seek
  produced.
- Also dropped: the SD plugin system (no long-lived stream, no live board) and
  a relay server like the Instapaper bridge (hosting for no gain).

## The design

### Flow

```
first run ─▶ SIGN IN: explain + keyboard for the token ─▶ check token (GET /api/account)
                                                                  │
MENU: time control ▸ rated/casual ▸ PLAY  ·  RESUME if a game is running  ·  FORGET TOKEN
  │ PLAY
SEEKING "Looking for an opponent" + CANCEL ── seek stream closes ─▶ GET /api/account/playing
  │                                                                   │ no new real-time game: seek
  │                                                                   │ expired → back to MENU with a note
  ▼ a new real-time standard game
GAME: board, both clocks, players + ratings, last move, actions
  │ status leaves "started"
RESULT: who won and how ─▶ NEW GAME (same time control) / MENU
```

Back leaves through the shelf from the menu, cancels the seek from SEEKING, and
from GAME it asks first ("Leave the game? Your clock keeps running"). Leaving
does not resign. RESUME brings the game back.

### Finding the game a seek produced

Before seeking, the app notes the `gameId`s already in `/api/account/playing`.
When the seek stream ends without an error, it fetches the list again. A
real-time (`speed` rapid or classical), standard game that was not there
before is the new one. If there is none, the seek expired. This uses one
connection where the API's suggested event stream would hold a second open for
the whole wait.

How the seek can end (builder's calls, settled at design time):

- **A clean close after a 200** means matched or expired. The app fetches the
  games list, and if no new game is there yet it tries twice more, one second
  apart, before saying "No opponent found" and going back to MENU.
- **A non-200 answer** (400 or 429, for example) shows Lichess's own error text
  on MENU. A 429 also greys PLAY out for 60 seconds.
- **A transport failure** (Wi-Fi gone, TLS error) shows "Lost the connection" on
  MENU. It is not treated as an expired seek.
- **CANCEL** closes the stream and then checks the games list once, because a
  match can land just as you cancel. If a new game is there, the app goes into
  it.

### Checking for a running game

On entry to MENU (and back from RESULT) the app fetches
`/api/account/playing` in the background. The menu draws at once with PLAY
available, and RESUME appears when the answer shows a real-time standard game.
While that check is still running, PLAY waits for it, so the app never seeks
while a game is already in progress.

### Clocks

Each `gameState` gives `wtime` and `btime` exactly. The app keeps the clock of
the side to move counting down locally from the moment that line arrived, and
redraws once a second while a game is running. CLOCK's stopwatch already
redraws that often. Each new `gameState` replaces the local reckoning, so drift
never builds up. When the side to move runs out, the clock shows 0:00 and stays
there until Lichess's own `outoftime` status arrives.

### Moves

The position is rebuilt from `initialFen` plus the full `moves` list in every
`gameState`, not patched move by move, so a missed line can never desync the
board. The rebuild uses `chess::parseFen` and `chess::makeMove`, with each UCI
move matched against `generateLegalMoves`; a move that matches nothing is a
protocol error (logged, and the board falls back to the last good state).

A tap move is checked against the legal moves of the current position, shown
at once as pending, and posted. Lichess's next `gameState` confirms it. If the
post fails, the pending move is withdrawn with a note. Promotion asks which
piece, the way CHESS does.

### Draw offers

- **The opponent's offer** (`wdraw` or `bdraw` set on their side) shows as a
  band on the game screen: "Draw offered", with ACCEPT and DECLINE. It goes
  away when a `gameState` arrives without the flag. Making a move declines it,
  as it does on Lichess.
- **Your own offer** turns OFFER DRAW into a disabled "Draw offered" until a
  `gameState` arrives without your flag.
- Each of the three variants of the game screen has to show where this band
  goes.

### Results

The RESULT screen covers every status: `mate`, `resign`, `stalemate`,
`timeout` (the opponent left and the win was claimed), `draw`, `outoftime`,
`cheat`, `variantEnd`, `insufficientMaterialClaim` and `unknownFinish`. For
`aborted` and `noStart` it says "Game aborted" and still offers NEW GAME, so
the flow has one way out of a game. Each line reads from your side ("You won
on time", "Draw by stalemate"), using `winner` against your color.

### Network

- `LichessHttp` is a thin wrapper over `freeink::SecureHttpClient` with
  `setCACert` set to the roots lichess.org chains to, kept in a constant.
  `BridgeHttp.cpp` is the pattern. It sets `Authorization: Bearer <token>`, the
  fork's User-Agent, and timeouts.
- **Certificate dates:** checking the certificate needs a sane clock.
  `WifiSelectionActivity` already resyncs the clock on a join whenever it reads
  earlier than the firmware's build day (`clockPredatesBuild()`), and
  `BridgeHttp` relies on the same thing.
- **Stream task.** A FreeRTOS task owns one client and reads the game stream
  (or the seek stream) line by line through a fixed line buffer.
  `SecureHttpClient::GET(onData, shouldAbort)` already delivers a body
  piece by piece as it arrives, so no new HTTP client is needed. `shouldAbort`
  is how CANCEL and `onExit` end it. A complete
  `gameFull` with a long `moves` string can run to a few KB, so the buffer
  lives in PSRAM. Each line is parsed into a small event struct and handed to
  the main loop through a FreeRTOS queue. The task never touches the renderer
  or the activity's state.
- **Command connection.** Moves, resign, abort, draw and claim go out as short
  POSTs from a second client that keeps its connection alive between moves.
  They run on the same task as the stream through a command queue, or on a
  second worker; the builder chooses. Either way the main loop never blocks.
- **Wi-Fi** is joined with `WifiSelectionActivity`, the way HackerNews and
  Instapaper do it (`HackerNewsActivity.cpp:137`), and released in `onExit`.
- **Memory:** on the Sticky, call `useWolfsslPsramAllocators()` at boot as the
  Picco does: one line widening the `#if` in `src/main.cpp`, recorded in
  `LOCAL_SCOPE.md`'s seam table. Before and after it, log free internal heap
  (`heap_caps_get_free_size(MALLOC_CAP_INTERNAL)`) and the largest internal
  block at the start of each TLS connection. This is Sticky-wide on purpose:
  it only prefers PSRAM, falls back to internal memory, and frees through the
  same `free()`, and the Picco has run it already. The device checklist
  therefore includes one sync in Instapaper and one HackerNews load.
- **Fallback if two sessions still do not fit:** the command client drops
  keep-alive and connects per command, so at most one handshake runs beside the
  stream. That costs about a second per move, which beats failing the game.
- **Reconnect:** if the game stream drops while the game is running, the task
  reconnects with backoff (1 s, 2 s, 5 s, then every 10 s), and the screen
  marks the connection as lost. Lichess sends a fresh `gameFull` on reconnect.
  A 429 waits 60 s. A 401 means the token is bad, so the app forgets the
  "verified" mark and goes to SIGN IN.

### Token

- Typed on `toybox::drawSearchKeyboard` (`src/apps_local/ui/ToyboxKeyboard.h`),
  as Weather types its city. Its QwertyEn layout has Shift for case and `_` on
  the second symbols page, and a token is `lip_` plus about 20 letters and
  digits.
- The SIGN IN screen gives the steps rather than a URL too long to copy:
  "On lichess.org open Preferences → API access tokens → New token, tick *Play
  games with the board API*, create it, and type it here." The full prefilled
  link goes in `docs/apps/lichess.md`.
- Checked once with `GET /api/account`. The username is kept for display.
- Stored on SD in the app's own file, `/.crosspoint/lichess.json`, together
  with the username, the chosen time control and the rated switch. It is
  written only when one of those changes. The token is never logged, not even
  partly. FORGET TOKEN removes the token and username and keeps the
  preferences.

### Files

```
src/apps_local/lichess/
  LichessCore.{h,cpp}      freestanding: NDJSON line → event, account/playing JSON →
                           game list, moves string → Position, clock reckoning,
                           result text selection, seek-outcome decision, menu model
  LichessScreens.{h,cpp}   freestanding builders: menu, sign-in, seeking, game, result
  LichessHttp.{h,cpp}      TLS client, CA roots, request helpers
  LichessStream.{h,cpp}    the stream task, its queues and reconnect policy
  LichessActivity.{h,cpp}  thin: Wi-Fi, storage, input, drawing, shelf
host-tests/lichess/run.sh  host tests for LichessCore (+ a block in host-tests/ui)
docs/apps/lichess.md       what it does, how to set it up, what is not tested
```

`LichessCore` parses with a small freestanding JSON reader of its own, the way
`WeatherCore` does, rather than ArduinoJson. The fork's host-test builds keep
ArduinoJson off the include path on purpose, so that a core's parsing cannot
quietly become device-only. Its inputs are byte strings, so the host tests can
feed it real NDJSON from the API's examples and from games.

### Registration and repo chores

Shelf row after the last one (`src/apps_local/Shelf.cpp`), a Lucide icon in
`tools_local/toybox/icons.txt` (suggestion: `swords`, or `crown` if CHESS
already uses a knight), the README app count and table row, the site card, and
the `docs/buttons.md` census, as `AGENTS.md` says a feature branch carries them.

## Testing

- **Host tests first** (`host-tests/lichess`): NDJSON parsing for each event
  type including unknown types and fields; `moves` replay from the start
  position and from a FEN, castling in both UCI spellings, promotion, en
  passant; an illegal UCI move rejected; clock reckoning (side to move,
  increments, never below zero, reset on each state); the seek-outcome decision
  (new game found, none found, a correspondence game present that must be
  ignored); `/api/account/playing` parsing; result text for every `status`
  value; and the menu model. Screens get a block in `host-tests/ui`.
- **Simulator:** the three variants of the game screen, rendered with
  `sim-shot.sh` from real mid-game positions with both clocks running, and
  composed with `tools_local/compose_shots.py`. The menu and result screens get
  the same treatment if their layout is not obvious.
- **Gates:** `scripts_local/check.sh --tests` shows no failures beyond the ones
  already on `personal` (clang-format missing, backgesture, fmtwidth on
  learn/, forkoverrides, link/prewarmscope, nodash, wakepolicy, wikipedia), and
  `pio run -e sticky` builds.
- **On the device (Daryl):** sign in, play a casual 10+0 to the end, resign
  one, take a draw offer, pull Wi-Fi mid-game and watch it resume, and check
  the internal-heap log lines during a game.

## Left to the builder

- Whether commands run on the stream task or on a second worker.
- The exact CA roots, read from lichess.org's current chain and checked against
  what the fork already carries.
- Line-buffer size, queue depth, and the stack size of the stream task.
- Copying the board drawing from `ChessActivity` (geometry, `drawPieceAt`,
  hit-testing that shares geometry with drawing) and how to trim it.
- Exact copy for every message, through `tr()`.
