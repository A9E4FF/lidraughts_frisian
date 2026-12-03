# rún in the browser (WebAssembly)

A browser build of the vendored rún engine for the local site's analysis board. It runs from a page opened from
disk (`file://`) as well as over http, and speaks the same Web Worker message interface as lidraughts' Scan builds
in `public/vendor/scan/`, so `ui/ceval` only needs a different way to create the worker (task R3).

## Files

| File in `public/vendor/run/` | Size | What |
|---|---|---|
| `run-engine.js` | 0.77 MB | loader (`window.RunEngine`) with the engine worker inside (wasm inlined as base64, all four variants) |
| `run-data-eval_frisian8.js` | 10.15 MB | 8x8 network `eval_frisian8.net` (7.6 MB, base64) |
| `run-data-eval_frisian10.js` | 10.25 MB | 10x10 network `eval_frisian10.net` (7.7 MB, base64) |
| `run-data-eval_frisian12.js` | 9.44 MB | 12x12 network `eval_frisian12.net` (11.2 MB, gzip + base64) |
| `run-data-book_frisian10.js` | 1.94 MB | 10x10 opening book (5.2 MB, gzip + base64); only for `go think`, not for analysis |

What a variant downloads: `maleys10` only `run-engine.js` (0.77 MB); `frisian8` 10.9 MB; `frisian10` 11 MB;
`frisian12` 10.2 MB.

**One engine, data per variant.** The engine code is the same for all variants and small; what differs is data.
So there is one engine bundle that switches with the Hub line `set-param name=variant value=...` (R1), and the
data scripts are loaded lazily: the loader watches the lines sent to the worker and, before passing on
`set-param name=variant value=frisian10|frisian12` or `set-param name=book value=true`, loads the matching
`run-data-*.js` with a `<script>` tag, decodes it and writes it into the worker's file system (`data/<name>`).
Lines after it wait, in order. Data is downloaded and decoded once per page, whatever the number of workers.

## Why it works from disk

Browsers refuse `fetch`, XHR and `new Worker(url)` for `file://` URLs. So:
- everything is a plain script loaded with `<script>` tags (`-sSINGLE_FILE=1`, base64 encoding, data as string
  literals in `run-data-*.js`);
- the worker is started from a `Blob` URL of the worker source, which `run-engine.js` carries as a string;
- gzip data is decompressed with `DecompressionStream` (Chrome 80, Firefox 113, Safari 16.4).
Over http the same files work unchanged (a CSP must allow `worker-src blob:`).

## Usage (for R3)

```html
<script src="vendor/run/run-engine.js"></script>
```
```js
const w = RunEngine.createWorker();          // instead of new Worker(scanUrl): postMessage, onmessage,
w.onmessage = e => protocol.received(e.data); // addEventListener('message'), onerror, terminate
w.postMessage('hub');
w.postMessage('set-param name=variant value=' + RunEngine.siteVariants[variantKey]); // frisian -> frisian10, ...
w.postMessage('init');
w.postMessage('pos start'); w.postMessage('level depth=20'); w.postMessage('go analyze');
w.postMessage('stop');                        // aborts the search; the engine answers "done ..."
```
- `RunEngine.siteVariants`: site key → rún variant (`frisian8`, `frisian`→`frisian10`, `frisian12`, `maleys`→`maleys10`).
- `RunEngine.preload(variant, book?)` starts loading a variant's data early; `RunEngine.dataSize(variant, book?)`
  gives its size in bytes (for a "downloading" note).
- The worker also accepts `'quit'` (closes it), like the Scan workers.

## How it is built

`sh engine/run/wasm/build.sh` (Emscripten 7.0.1 on `PATH`: `source emsdk/emsdk_env.sh`) compiles the unchanged
`engine/run/src/*.cpp` except `thread.cpp`, plus:
- `input_wasm.cpp`, which replaces `thread.cpp`: Hub lines come from the exported `scan_command(line)` (called by
  the worker for every message) into a queue that the unchanged Hub loop in `main.cpp` reads. When the queue is
  empty the loop suspends (Asyncify) until the next line. During a search, `has_input()` gives the worker's event
  loop a turn every 20 ms, so `stop` (or any other line) aborts a search exactly as on stdin.
- `pre.js`: the worker side (onmessage → `scan_command`, stdout → `postMessage`), `scan.ini` (book off,
  `frisian8` by default so that `init` needs no data, one thread).
- `pack.js`: wraps the Emscripten output and the data files into the scripts above.

Single-threaded, no `-pthread`; no BMI2 or popcnt intrinsics (`nnet10.cpp` uses its portable `_pext_u64` fallback
without `__BMI2__`, `libmy.hpp` uses `__builtin_popcountll`, which compiles to wasm's `i64.popcnt`); wasm
exceptions (`-fwasm-exceptions`, rún's search aborts with an exception); 8 MB stack (the search's frames are large;
1 MB overflows at depth 8). The build is reproducible: CI rebuilds it and fails if `public/vendor/run` differs.

## Test

    sh engine/run/build.sh                                  # the native engine, as reference
    node engine/run/wasm/test/browser_test.js public/vendor/run 8

Opens a page from `file://` in headless Chromium (Playwright) and, for each variant, sends `hub`,
`set-param name=variant`, `init`, `pos start`, `level depth=8`, `go analyze`. Passes when the `done` line and the
whole depth-8 `info` line (score, nodes, PV) equal the native engine's, with no console errors or failed loads.
Also checks that each variant loads exactly its own data (8x8 its network, Maleys none), that the 10x10 book answers
`go think`, and that `stop` ends an
unlimited search. Maleys is compared at depth 4: rún's own Maleys search explodes from the start position
(depth 7 takes 57 M nodes, ~95 s natively), an engine matter outside this build.

Results (2026-12-03, cloud container, Chromium): identical to native node for node in all four variants;
8x8 49 ms, 10x10 166 ms, 12x12 233 ms at depth 8; Maleys depth 4 (6.5 M nodes) 24.5 s in wasm vs 11.5 s natively,
so the wasm build is about half the native speed; `done` arrives 12-17 ms after `stop`.
