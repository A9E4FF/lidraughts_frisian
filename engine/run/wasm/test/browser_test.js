// lidraughts_frisian (R2): the rún WebAssembly build analyses all four variants in headless Chromium from file://,
// and gives the same result as the native engine at the same depth.
//   node engine/run/wasm/test/browser_test.js [public/vendor/run] [depth]
// Needs Playwright with Chromium (require('playwright')) and the native engine (sh engine/run/build.sh).
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawn } = require('child_process');
const { pathToFileURL } = require('url');
const { chromium } = require('playwright');

const RUN = path.resolve(__dirname, '../..');
const OUT = path.resolve(process.argv[2] || path.join(RUN, '../../public/vendor/run'));
const DEPTH = parseInt(process.argv[3] || '8', 10);
const VARIANTS = ['frisian8', 'frisian10', 'frisian12', 'maleys10'];
// rún's Maleys search is very slow from the start position (depth 7: 57 M nodes, about 95 s natively), so it is
// compared at a lower depth
const depthOf = v => (v === 'maleys10' ? Math.min(DEPTH, 4) : DEPTH);
const SETUP = ['set-param name=tt-size value=20']; // same table size on both sides, so the searches are identical

// what both engines must agree on: the "done" line and the last full-depth "info" line without time and speed
function summary(lines, depth) {
  const done = lines.filter(l => l.startsWith('done')).pop();
  const info = lines.filter(l => l.startsWith('info depth=' + depth + ' ')).pop();
  return { done, info: info && info.replace(/ (time|nps|speed)=\S+/g, '') };
}

// "quit" only after "done": any line that arrives during a search aborts it, as "stop" does
function native(variant, depth) {
  return new Promise((resolve, reject) => {
    const p = spawn('./scan', ['hub'], { cwd: RUN });
    let out = '';
    p.stdout.on('data', d => {
      out += d;
      if (/^done/m.test(out) && !p.stdin.destroyed) p.stdin.end('quit\n');
    });
    p.on('error', reject);
    p.on('close', () => resolve(summary(out.split('\n'), depth)));
    p.stdin.write(['hub', `set-param name=variant value=${variant}`, ...SETUP, 'init', 'pos start', `level depth=${depth}`,
      'go analyze'].join('\n') + '\n');
  });
}

const PAGE = `<!doctype html><meta charset="utf-8"><title>rún wasm test</title>
<script src="${pathToFileURL(path.join(OUT, 'run-engine.js')).href}"></script>
<script>
function analyse(variant, setup, depth) {
  return new Promise(function (resolve, reject) {
    var w = RunEngine.createWorker(), lines = [], t0 = Date.now();
    var timer = setTimeout(function () { w.terminate(); reject(new Error(variant + ': timeout, got ' + lines.join(' | '))); }, 240000);
    w.onerror = function (e) { reject(new Error(variant + ': ' + (e.message || e))); };
    w.onmessage = function (e) {
      lines.push(e.data);
      if (e.data.indexOf('done') === 0) { clearTimeout(timer); w.terminate(); resolve({ lines: lines, ms: Date.now() - t0 }); }
    };
    ['hub', 'set-param name=variant value=' + variant].concat(setup, ['init', 'pos start', 'level depth=' + depth, 'go analyze'])
      .forEach(function (l) { w.postMessage(l); });
  });
}
// the 10x10 opening book, loaded on "set-param name=book value=true": a book move comes without a search depth
function bookTest() {
  return new Promise(function (resolve, reject) {
    var w = RunEngine.createWorker(), lines = [];
    w.onmessage = function (e) {
      lines.push(e.data);
      if (e.data.indexOf('done') === 0) { w.terminate(); resolve(lines); }
    };
    ['hub', 'set-param name=variant value=frisian10', 'set-param name=book value=true', 'init', 'pos start', 'level depth=6', 'go think']
      .forEach(function (l) { w.postMessage(l); });
    setTimeout(function () { w.terminate(); reject(new Error('book: no done line ' + lines.slice(-3).join(' | '))); }, 60000);
  });
}
// an unlimited search must stop on "stop", like the native engine reading stdin
function stopTest() {
  return new Promise(function (resolve, reject) {
    var w = RunEngine.createWorker(), lines = [], tStop = 0;
    w.onmessage = function (e) {
      lines.push(e.data);
      if (e.data.indexOf('done') === 0) { w.terminate(); resolve({ lines: lines, afterStop: tStop ? Date.now() - tStop : -1 }); }
    };
    ['hub', 'set-param name=variant value=frisian10', 'init', 'pos start', 'level infinite', 'go analyze']
      .forEach(function (l) { w.postMessage(l); });
    setTimeout(function () { tStop = Date.now(); w.postMessage('stop'); }, 3000);
    setTimeout(function () { w.terminate(); reject(new Error('stop: no done line ' + lines.slice(-3).join(' | '))); }, 15000);
  });
}
</script>`;

(async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'run-wasm-'));
  const page_ = path.join(dir, 'index.html');
  fs.writeFileSync(page_, PAGE);

  const browser = await chromium.launch();
  const page = await browser.newPage();
  const problems = [];
  page.on('console', m => { if (m.type() === 'error' || m.type() === 'warning') problems.push(`console ${m.type()}: ${m.text()}`); });
  page.on('pageerror', e => problems.push('page error: ' + e.message));
  page.on('requestfailed', r => problems.push('request failed: ' + r.url()));
  const requested = [];
  page.on('request', r => requested.push(path.basename(r.url())));
  await page.goto(pathToFileURL(page_).href);

  let fail = 0;
  for (const v of VARIANTS) {
    const depth = depthOf(v);
    const before = requested.length;
    const res = await page.evaluate(([v, s, d]) => analyse(v, s, d), [v, SETUP, depth]);
    const fresh = requested.slice(before).filter(f => f.startsWith('run-data-'));
    const web = summary(res.lines, depth);
    const nat = await native(v, depth);
    const ok = web.done && /move=\S+/.test(web.done) && web.done === nat.done && web.info === nat.info;
    console.log(`${ok ? 'ok  ' : 'FAIL'}  ${v.padEnd(9)} depth ${depth} ${String(res.ms).padStart(6)} ms  wasm: ${web.done}`);
    console.log(`                           ${web.info}`);
    if (!ok) { console.log(`      native: ${nat.done}\n              ${nat.info}`); fail = 1; }
    const data = requested.filter(f => f.startsWith('run-data-'));
    console.log(`                           data scripts loaded so far: ${data.join(', ') || 'none'}`);
    // each variant downloads exactly its own data: frisian8 its 8 x 8 network, maleys10 nothing
    const want = { frisian8: ['run-data-eval_frisian8.js'], maleys10: [] }[v];
    if (want && JSON.stringify(fresh) !== JSON.stringify(want)) { console.log(`FAIL  ${v} loaded ${fresh}`); fail = 1; }
    if (v === 'maleys10' && fresh.length) { console.log('FAIL  maleys10 must not load data'); fail = 1; }
  }

  const book = await page.evaluate(() => bookTest());
  const bookInfo = book.filter(l => l.startsWith('info')).pop() || '';
  const bookOk = !/depth=/.test(bookInfo) && /pv=/.test(bookInfo) && requested.includes('run-data-book_frisian10.js');
  console.log(`${bookOk ? 'ok  ' : 'FAIL'}  book      ${bookInfo} / ${book.filter(l => l.startsWith('done')).pop()}`);
  if (!bookOk) fail = 1;

  const stop = await page.evaluate(() => stopTest());
  const stopOk = stop.afterStop >= 0 && stop.afterStop < 1000;
  console.log(`${stopOk ? 'ok  ' : 'FAIL'}  stop      "done" ${stop.afterStop} ms after "stop": ${stop.lines.filter(l => l.startsWith('done')).pop()}`);
  if (!stopOk) fail = 1;

  const sizes = fs.readdirSync(OUT).map(f => `${f} ${(fs.statSync(path.join(OUT, f)).size / 1e6).toFixed(2)} MB`);
  console.log('bundle: ' + sizes.join(', '));

  if (problems.length) { console.log(problems.join('\n')); fail = 1; }
  await browser.close();
  fs.rmSync(dir, { recursive: true, force: true });
  console.log(fail ? 'some wasm checks FAILED' : 'all wasm checks passed');
  process.exit(fail);
})().catch(e => { console.error(e); process.exit(1); });
