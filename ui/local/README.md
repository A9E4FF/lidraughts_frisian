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
`app/views/board/userAnalysisI18n.scala`.

Engine analysis: `public/vendor/run` (rún as WebAssembly, `engine/run/wasm`) is copied to `engine/` and
`engine/run-engine.js` is loaded with a `<script>` tag. `ui/ceval` then starts its workers through
`window.RunEngine.createWorker()` instead of Scan's `vendor/scan/*.wasm.js` (all four variants; `engine/` is
only loaded for the variant in use: 8x8 about 10 MB, 10x10 about 11 MB, 12x12 about 10 MB; Maleys needs no data).

## Build and test

```sh
./ui/build dev                          # Node 14
(cd core && sbt draughtsJS/rulesJs)     # JDK 8 + sbt
ui/local/build.sh                       # -> dist/local-site/
node ui/local/test/smoke.js             # needs the playwright package and Chromium
```

The smoke test opens the page via `file://`, plays 32-28 19-23 28x19 by clicking the board,
checks the move list, the FEN and that the console stayed clean, and writes screenshots to
`dist/local-site-screenshots/`.
