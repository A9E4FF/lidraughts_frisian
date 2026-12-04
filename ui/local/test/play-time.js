/*
 * Time-per-move test of the local site's play mode: starts a game at depth 16 with 1 second per move
 * and checks that rún's replies come within a few seconds (without the cap a depth-16 search takes
 * longer in the middle of a game). Plays the human side with a legal move, four times, on Frisian 10x10.
 *
 * Usage: node ui/local/test/play-time.js [siteDir]. Needs the `playwright` package with Chromium.
 */
const path = require('path');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../../..');
const siteDir = path.resolve(root, process.argv[2] || 'dist/local-site');
const LIMIT_S = 3; // seconds allowed for a reply when the cap is 1 second

function fail(msg) { console.error('FAIL: ' + msg); process.exit(1); }

(async () => {
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 1280, height: 900 } });
  const errors = [];
  page.on('pageerror', e => errors.push('pageerror: ' + e.message));
  page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
  await page.goto('file://' + path.join(siteDir, 'index.html') + '?variant=frisian10&colour=white&depth=16&seconds=1');
  await page.waitForSelector('main.analyse cg-board piece');
  await page.waitForFunction(() => window.lidraughts.localAnalyse && window.lidraughts.localAnalyse.ctrl().practice, null, { timeout: 60000 });
  const times = [];
  for (let i = 0; i < 4; i++) {
    await page.waitForFunction(() => {
      const c = window.lidraughts.localAnalyse.ctrl();
      return c.gameOver() || (c.turnColor() === 'white' && c.draughtsground.state.movable.dests && Object.keys(c.draughtsground.state.movable.dests).length > 0);
    }, null, { timeout: 60000 });
    const ply0 = await page.evaluate(() => window.lidraughts.localAnalyse.ctrl().node.ply);
    await page.evaluate(() => {
      const c = window.lidraughts.localAnalyse.ctrl();
      const d = c.draughtsground.state.movable.dests, keys = Object.keys(d), o = keys[Math.floor(keys.length / 2)];
      c.draughtsground.move(o, d[o][0]);
    });
    const t0 = Date.now();
    await page.waitForFunction(p => window.lidraughts.localAnalyse.ctrl().node.ply >= p + 2, ply0, { timeout: 30000 })
      .catch(() => fail('rún did not reply within 30 s'));
    times.push((Date.now() - t0) / 1000);
  }
  await browser.close();
  console.log('reply times (s): ' + times.map(t => t.toFixed(1)).join(', '));
  const slow = times.filter(t => t > LIMIT_S);
  if (slow.length) fail(`replies took more than ${LIMIT_S} s with a 1 s cap: ${slow.join(', ')}`);
  if (errors.length) fail('console errors: ' + JSON.stringify(errors.slice(0, 5)));
  console.log('OK: replies within ' + LIMIT_S + ' s at depth 16 with a 1 s cap, no console errors');
})().catch(e => fail(e.message));
