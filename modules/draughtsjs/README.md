# draughtsjs: the rules in the browser

The local site has no server, so the analysis board gets its legal moves from this code: the
rules module (`modules/draughts`) compiled to JavaScript with Scala.js, plus a port of the
server's `anaDests` / `anaMove` handlers.

## Build

    cd core
    sbt draughtsJS/rulesJs        # optimised build -> public/compiled/draughts-rules.min.js
    sbt draughtsJS/fastLinkJS     # debug build -> core/draughts-js/target/scala-2.11/draughts-js-fastopt/main.js

The output is a plain script (no module system, ES5.1) that defines `window.DraughtsRules`, so
it also loads from a page opened from disk (`file://`). About 830 KB minified, 210 KB gzipped.

## API (`window.DraughtsRules`)

| Call | Returns |
| --- | --- |
| `anaDests(d)` | `{t: "dests", d}`: exactly the server's answer to the socket message `anaDests` with payload `d` |
| `anaMove(d)` | `{t: "node", d}` or `{t: "stepFailure", d}`: the server's answer to `anaMove` |
| `dests(variant, fen, path)` | the `d` of the dests answer |
| `move(variant, fen, orig, dest, path, uci?, fullCapture?)` | the `d` of the node answer, or `{error}` |
| `variants()` | `[{key, id, name, boardSize, initialFen}]` |
| `initialFen(variant)` | start position FEN |
| `normalizeFen(variant, fen)` | the FEN as the server would store it, or `null` if invalid |
| `importPdn(pdn)` | `{variant, fen, tags, moves: [{ply, uci, san, fen}], error?}` (main line) |

`d` is the object the analysis board passes to `send('anaDests' | 'anaMove', d)` in
`ui/analyse/src/socket.ts` (`variant`, `fen`, `path`, `orig`, `dest`, `uci`, `fullCapture`,
`puzzle`, `ch`). Wiring it into `ui/analyse` is task L2. PDN export already runs in the browser
(`ui/analyse/src/pdnExport.ts`).

## Layout

- `src/main`: shared code (JVM and JS). `Analysis.scala` is a line-by-line port of
  `modules/socket/src/main/AnaDests.scala`, `AnaMove.scala` and the node writer of
  `modules/tree/src/main/tree.scala`, with play-json replaced by a small `Json` tree.
  **If those server files change, change `Analysis.scala` the same way**; the parity test fails otherwise.
- `src/js`: the `@JSExportTopLevel("DraughtsRules")` object.
- `src/test`: `AnalysisParityTest` (JVM). It compiles the real server files `AnaDests.scala`,
  `AnaMove.scala`, `tree.scala`, `Eval.scala` and `PimpedJsObjects.scala` unchanged (with
  tiny stand-ins for lidraughts' common helpers) and checks about 8,800 requests against
  `Analysis`: fixed capture/king positions plus deterministic random games in Frisian,
  Standard, Russian, Brazilian, Antidraughts and Frysk, each position asked with and without
  `fullCapture` and `puzzle`, each move sent with the full uci and as a first capture step.
  It writes the requests with the server answers to `core/draughts-js/target/parity-cases.json`.
- `src/test-js/parity.js`: replays those requests against the Scala.js build in Node
  (`node parity.js <main.js> <parity-cases.json>`); `smoke.html` loads the optimised build
  from disk in a browser.

## What Scala.js needed (spike findings)

| Dependency | JVM | Browser |
| --- | --- | --- |
| Scala.js | n/a | 1.12.0, the last release that supports Scala 2.11.12 |
| scalaz-core | 7.2.16 (unchanged) | 7.2.35 (7.2.30 is the first 7.2.x with a Scala.js 1.x build) |
| scala-parser-combinators | 1.0.6 | 1.1.2 (`_sjs1`) |
| ornicar scalalib 6.7 | jar | no Scala.js build; MIT sources vendored in `modules/draughts/src/main-js/ornicar/scalalib` (without `Random`, which needs `SecureRandom`) |
| slf4j (`draughtsLog`) | unchanged | `main-js/draughtsLog.scala` writes warnings to the console |
| joda-time (`format/pdn`: clock comments, UTCDate/UTCTime tag formatters) | unchanged | small stand-ins in `main-js/shims/org/joda` (period printing H:MM:SS; date formatters are declared but only the server prints with them) |
| `java.text.DecimalFormat` (`Clock`) | unchanged | stand-in for the one pattern used (`#.##`) |

No file in `modules/draughts/src/main` changed: the JS build compiles the same sources and
swaps `draughtsLog.scala` for its `main-js` twin.

Known differences from the server: an `anaMove` with an unknown square returns a
`stepFailure` (the server drops the message silently); `lastUci` is not read, as on the server.

## Rules parity with rún (R7)

The site's rules and rún's rules must agree move for move. Two checks run in CI (job `rules-parity`):

- `src/test-js/rules-parity.js` plays random games with the site's legal moves and replays the same moves in rún's
  own generator (`engine/run/tools/parity`, built by `engine/run/build.sh`). At every ply it compares the complete
  legal moves (duplicate capture paths counted once), the side to move, whether the game ends, the winner at the end
  (Maleys: a blocked side wins) and the king-move counters (the three-move rule, read from the site's FEN and from
  the engine; a counter counts only while its king stands on that square and its side has men). Run locally with
  `node src/test-js/rules-parity.js ../../public/compiled/draughts-rules.min.js ../../engine/run/tools/parity 300 1 400`.
- `src/test-js/rules-pv.js` searches random positions with rún (Hub: `pos start moves=...`, `go analyze`) and plays
  every move of every principal variation on the site's board. Hub notation of a capture is `from x to x captured...`
  (rún's `to_hub`), matched on origin, destination and captured set.

Results (3 seeds x 300 games per variant, all four variants):

- 0 mismatches in legal moves, side to move, game end, winner and effective king-move counters.
- Found and fixed: a capture of two or more pieces did not reset the mover's king-move counter. `FrisianRules.finalizeBoard`
  returned early for the last step of a multi-capture (`finalSquare` is false there) because it still counted the
  captures "remaining". Single captures were already right. rún and `engine/run/rules/frisian_ref.py` both reset the
  counter on any capture. Fixed by treating a capture as complete once its captured count reaches the capture length.
- PV check (`rules-pv.js`, 40 positions per variant, search limited to 50,000 nodes): 1,862 PV moves checked, 0 mismatches.
  Maleys positions are taken from the first 2-7 plies only: rún's Maleys searches from deeper positions can run for
  minutes and do not return within the node limit (see task G1).

Differences that are not legal-move differences (reported, not changed here):

- The site applies the Frisian endgame draws (2- and 7-move rules, `FrisianRules.maxDrawingMoves`, `autoDraw`). rún has
  no such rule: it plays on, so the harness stops a game at the site's draw and does not compare what follows.
  About 2-7 games in 300 per variant reach it.
- The site keeps a king-move counter after the king it belongs to is captured (rún clears it). It cannot change a legal
  move, because a counter only applies to a king standing on its square, but the FEN and the position hash differ.
  The harness ignores such counters and counts them.
- rún's search treats a repetition as a draw in every variant (`search.cpp`, `Node::is_draw`). The site does not
  apply threefold repetition to Frisian (`DraughtsHistory.threefoldRepetition`).
