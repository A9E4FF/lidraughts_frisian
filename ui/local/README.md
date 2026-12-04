# Local site

`dist/local-site/index.html` is lidraughts' free analysis board as a page that opens from disk,
with no server. It loads the normal compiled UI (`lidraughts.site.js`, `lidraughts.analyse.js`)
and CSS unchanged; `src/local.js` is the only new code:

- builds the JSON the server would send for `/analysis/<variant>` (a synthetic game at the
  variant's start position, default preferences with field-number notation),
- fills the variant menu (the `mselect` of `app/views/board/userAnalysis.scala`) with the variants
  `DraughtsRules.variants()` marks `visible` (`Variant.visible` in the rules module), so new
  variants show up once they are added there; `index.html?variant=<key>` opens one,
- replaces the socket: `anaDests` and `anaMove` are answered by `DraughtsRules` (the Scala.js
  build of `modules/draughts`, see `modules/draughtsjs`), everything else is ignored,
- points asset URLs at `assets/`, drops server XHRs, and plays sounds with HTML5 audio.

The English strings are generated from `translation/source/*.xml` for the keys listed in
`app/views/board/userAnalysisI18n.scala` and `app/views/board/bits.scala`; the local pages' own
English text is `LOCAL_TEXT` in `build.js` (the build fails when a `t('key')` has no entry).

Pages (both are assembled by `build.js`):

- `index.html`, the analysis board: `?variant=<key>` picks the variant (else the one used last
  time), `?fen=<fen>` opens a position (checked with `normalizeFen`), `#pdn=<encoded PDN>` opens a
  game at its last move (the variant comes from the GameType tag; `40,W,8,8,N2,0` is 8x8 and
  `40,W,12,12,N2,0` is 12x12, Maleys uses the internal number 93). `start.js` reads these.
  The side panel has "Open PDN file" and "Download PDN"; the PDN box and the FEN box import
  what they are given. Study, continue-from-here, play-against-the-machine and puzzle links are
  hidden. Links to the board editor open `editor.html`.
- `editor.html`, the board editor: lidraughts' own `lidraughts.editor.js`, with the variants of
  `DraughtsRules.variants()`. Its "Analysis" link opens `index.html` with the position.

`src/common.js` (the no-server shims), `src/start.js` (the start state), `src/links.js` (link and
form adapters) are shared; `src/local.js` and `src/editor.js` are the page scripts.

Not stored: saved games and the board theme. Only the last variant is remembered, in
`localStorage` (ignored when the browser refuses it).

Engine analysis: `public/vendor/run` (rún as WebAssembly, `engine/run/wasm`) is copied to `engine/` and
`engine/run-engine.js` is loaded with a `<script>` tag. `ui/ceval` then starts its workers through
`window.RunEngine.createWorker()` instead of Scan's `vendor/scan/*.wasm.js` (all four variants; `engine/` is
only loaded for the variant in use: 8x8 about 10 MB, 10x10 about 11 MB, 12x12 about 10 MB; Maleys needs no data).

## Play against rún

`play.html` is the round page of lidraughts (`ui/round`, the page `app/views/round/player.scala` builds on the
server) with rún as the opponent. `src/play.js` makes the page's data (the JSON the server sends a round, see
`RoundData` in `ui/round/src/interfaces.ts`) and answers the round's socket messages the way the server does:

- the player's `move` is checked with `DraughtsRules.anaMove` and answered with a `move` message; the
  legal moves the round may play come from `DraughtsRules.situation` in the round's own format
  (`JsonView.possibleMoves`: two-digit squares, not the analysis board's one-letter squares),
- rún's move comes from its own search (`RunEngine.createWorker()`, the Hub protocol in `engine/run/protocol.txt`:
  `pos`, `level depth`, `level move-time`, `go think`, then `done move=`). Its notation (`32-28`, `28x19x23`:
  from, to, then the captured squares) is matched to the rules' legal move with the same squares and captures,
  so the move is played through the rules as any other,
- a `resign` ends the game with `endData`. The game ends when the side to move has no move (the other side
  wins) or the site's own draw rule applies (Frisian king endings). Repetition is not a draw.

The panel above the board ("Play against rún") has the options of the first site's Play Engine tab: variant,
colour, strength (rún's search depth, 4 to 16) and time per move (1 to 30 seconds). New game reloads the page
with `?variant=&colour=&depth=&seconds=`. When the game is over, "Analysis board" opens the game as a PDN in
`index.html`, where "Request a computer analysis" works as described below. The analysis board also links to
the play page ("Play against rún" in its side panel).

Not done: the opening book. rún uses its book only in a search that is not an analysis (`go` without
`analyze`); the play page uses `go think`, but the book is off (`set-param name=book value=false`), and book
data exists only for Frisian 10x10.

`node ui/local/test/play.js` plays a few moves per variant by clicking the board, resigns, and opens the analysis
board after the game. `node ui/local/test/play-time.js` checks the time per move at depth 16.

## Computer analysis of a game

The side panel has lidraughts' own "Request a computer analysis" button (the form of the game page,
`app/views/analyse/replay.scala`). `src/analysis.js` answers it in the browser: rún looks at every
position of the mainline in turn (depth 6, through the board's own engine), the evaluations go on the
nodes (centipawns, white's point of view), and the board gets the same summary a server analysis
gives (average centipawn loss, inaccuracies, mistakes, blunders at win-chance losses of 10, 20 and 30
points). lidraughts' advantage chart (`chart/acpl.js` with Highcharts, copied to `assets/` by the build)
replaces the button, in the markup of the game page's "Computer analysis" panel; a move added to the
game afterwards brings the button back. "Learn from your mistakes" is the board's own retrospection.

The page loads the CSS build `analyse.local` (`ui/analyse/css/_analyse.local.scss`): the free analysis
board plus the game page's summary (`_acpl.scss`), retrospection (`_retro.scss`) and computer-analysis
panel (`_computer-analysis.scss`, also used by the game page). The English texts of the retrospection
come from `app/views/analyse/jsI18n.scala`, like the rest of the board's strings.
`node ui/local/test/analysis.js` runs it from file://, including a check that the summary has no overlaps.

## Build and test

```sh
./ui/build dev                          # Node 14
(cd core && sbt draughtsJS/rulesJs)     # JDK 8 + sbt
ui/local/build.sh                       # -> dist/local-site/
node ui/local/test/smoke.js             # needs the playwright package and Chromium
node ui/local/test/editor-pdn.js        # editor, PDN and FEN import/export, all four variants
```

The smoke test opens the page via `file://`, plays 32-28 19-23 28x19 by clicking the board,
checks the move list, the FEN and that the console stayed clean, and writes screenshots to
`dist/local-site-screenshots/`.

The editor and PDN test generates a game per variant (seeded, with a capture and a promotion),
places a position in the editor, opens it in the analysis board, plays a move, downloads the
PDN, opens it from the file picker, imports the whole game, exports it and imports the file
again, comparing the FENs. Screenshots go to `dist/local-site-screenshots/`.


## Run on localhost

Opening `dist/local-site/home.html` from disk works. To run the site through a local web server
instead (same pages, same results):

```sh
sh ui/local/build.sh              # once, or after a change to the site
node ui/local/serve.js            # then open http://localhost:8080/
node ui/local/serve.js 9000       # another port
```

`serve.js` uses only Node (no install). It listens on 127.0.0.1 only, so other computers on your
network cannot reach it, and it serves only files inside the site folder. Stop it with Ctrl+C.
The smoke test runs against a server too: `LOCAL_SITE_URL=http://localhost:8080/index.html node ui/local/test/smoke.js`.
