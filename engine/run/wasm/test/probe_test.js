// lidraughts_frisian: the endgame database probe in the browser (engine/run/egdb, wasm/probe_wasm.cpp).
// For random Frisian 8x8 positions with 3 and 4 pieces, the value that RunEngine.probe() returns from file:// must
// equal the native `egdb probe` value (the expected values come from `egdb sample` in the same run).
//   node engine/run/wasm/test/probe_test.js [public/vendor/run] [count] [seed]
// Needs Playwright with Chromium, the native egdb tool (sh engine/run/egdb/build.sh 4) and the wasm bundle built
// with the databases (sh engine/run/wasm/build.sh). Prints the mismatches and exits non-zero on any.
'use strict';
const path = require('path');
const { execFileSync } = require('child_process');
const { pathToFileURL } = require('url');
const { chromium } = require('playwright');

const RUN = path.resolve(__dirname, '../..');
const OUT = path.resolve(process.argv[2] || path.join(RUN, '../../public/vendor/run'));
const COUNT = parseInt(process.argv[3] || '20', 10);
const SEED = parseInt(process.argv[4] || '11', 10);
const DATA = path.join(RUN, 'egdb/data');

// expected values: "<hub>\t<fen>\t<result>\t<dist>" per line
function samples(pieces) {
  return execFileSync(path.join(RUN, 'egdb/egdb'), ['sample', 'frisian8', DATA, String(pieces), String(COUNT), String(SEED + pieces)], { cwd: RUN })
    .toString().trim().split('\n').map(l => {
      const [, fen, result, dist] = l.split('\t');
      return { fen, result, dist: parseInt(dist, 10) };
    });
}

const PAGE = `<!doctype html><meta charset="utf-8"><title>rún probe test</title>
<script src="${pathToFileURL(path.join(OUT, 'run-engine.js')).href}"></script>`;

(async () => {
  const cases = [...samples(3), ...samples(4)];
  const browser = await chromium.launch();
  const page = await browser.newPage();
  const problems = [];
  page.on('console', m => { if (m.type() === 'error' || m.type() === 'warning') problems.push('console: ' + m.text()); });
  page.on('pageerror', e => problems.push('page error: ' + e.message));
  const fs = require('fs'), os = require('os');
  const file = path.join(fs.mkdtempSync(path.join(process.env.TMPDIR || '/tmp', 'probe-')), 'index.html');
  fs.writeFileSync(file, PAGE);
  await page.goto(pathToFileURL(file).href);
  let bad = 0;
  for (const c of cases) {
    const got = await page.evaluate(fen => RunEngine.probe('frisian8', fen), c.fen);
    const ok = got.result === c.result && (c.result === 'draw' || got.dist === c.dist);
    if (!ok) { bad++; problems.push(`${c.fen}: expected ${c.result} ${c.dist}, got ${got.result} ${got.dist}`); }
  }
  // other variants have no databases
  const none = await page.evaluate(() => RunEngine.probe('frisian', 'W:W1,2:B30'));
  if (none.result !== 'none') problems.push('frisian10 probe should be none, got ' + none.result);
  await browser.close();
  console.log(`${cases.length - bad} of ${cases.length} positions equal the native probe`);
  if (problems.length) { console.log(problems.join('\n')); process.exit(1); }
})().catch(e => { console.error(e); process.exit(1); });
