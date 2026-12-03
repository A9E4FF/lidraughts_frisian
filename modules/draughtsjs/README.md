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
