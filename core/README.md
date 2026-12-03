# core: standalone build of the rules module

`core/` builds `modules/draughts` (the draughts rules: boards, variants, move generation,
FEN, PDN) on its own, without Play and without the old sbt 0.13 / Typesafe repositories
the full server build needs. It is the base for:

- the rules tests (perft for every variant), run in CI;
- the browser build of the rules (Scala.js) used by the local site.

## Requirements

- JDK 8 (the module targets `jvm-1.8`; Scala 2.11 does not run on newer JDKs reliably)
- sbt 1.x launcher (the version is pinned in `core/project/build.properties`)

## Commands

    cd core
    sbt draughts/test             # compile the rules and run their tests
    sbt draughtsjsParity/test     # local analysis answers vs the real server classes
    sbt draughtsJS/rulesJs        # rules for the browser -> public/compiled/draughts-rules.min.js

`draughtsJS` compiles the same sources with Scala.js; see `modules/draughtsjs/README.md`.

The sources stay in `modules/draughts/src`; `core/build.sbt` only points at them, so the
server build and this build always compile the same code.

## UI build

The UI (`ui/`) builds with Node 14 (see `.nvmrc`; `node-sass` does not build on newer Node):

    yarn install
    PATH="$PWD/node_modules/.bin:$PATH" ./ui/build dev

Both builds run in `.github/workflows/ci.yml`.
