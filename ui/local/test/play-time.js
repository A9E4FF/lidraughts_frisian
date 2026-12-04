/*
 * Time-per-move test of the local site's play page (task L4): starts a game at depth 16 with 1 second per move
 * and checks that rún's replies come within a few seconds (without the cap a depth-16 search takes longer in the
 * middle of a game). The human side plays a legal move from the rules, four times, on Frisian 10x10 (White).
 *
 * Usage: node ui/local/test/play-time.js [siteDir]. Needs the `playwright` package with Chromium.
 */
const path = require('path');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../../..');
const siteDir = path.resolve(root, process.argv[2] || 'dist/local-site');
const LIMIT_S = 3; // seconds allowed for a reply when the cap is 1 second

function fail(msg) { console.error('FAIL: ' + msg); process.exit(1); }

// centre of a field on a board with white at the bottom (field 1 at the top left)
function centre(box, n, size) {
  const perRow = size / 2, sq = box.width / size;
  const row = Math.floor((n - 1) / perRow), col = 2 * ((n - 1) % perRow) + (row % 2 === 0 ? 1 : 0);
  return { x: box.x + (col + 0.5) * sq, y: box.y + (row + 0.5) * sq };
}

(async () => {
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 1280, height: 900 } });
  const errors = [];
  page.on('pageerror', e => errors.push('pageerror: ' + e.message));
  page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
  await page.goto('file://' + path.join(siteDir, 'play.html') + '?variant=frisian&colour=white&depth=16&seconds=1');
  await page.waitForSelector('.round__app cg-board piece');
  const box = await page.locator('.round__app cg-board').first().boundingBox();
  const times = [];
  for (let i = 0; i < 4; i++) {
    await page.waitForFunction(() => {
      const g = window.lidraughtsLocalPlay.game();
      return g.over || g.turn === g.human;
    }, null, { timeout: 60000 });
    await page.waitForTimeout(400); // the round page shows the reply after its animation
    if (await page.evaluate(() => window.lidraughtsLocalPlay.game().over)) break; // the game ended early
    const before = await page.evaluate(() => window.lidraughtsLocalPlay.game().sans.length);
    const move = await page.evaluate(() => {
      const g = window.lidraughtsLocalPlay.game();
      // a plain move when there is one; captures are forced in draughts, so otherwise a capture
      const all = window.DraughtsRules.situation('frisian', g.fen).moves;
      const plain = all.filter(m => !(m.taken || []).length);
      const legal = plain.length ? plain : all;
      const m = legal[Math.floor(Math.random() * legal.length)];
      return { orig: m.orig, dest: m.dest };
    });
    // the board ignores a click while rún's move is still animating: wait until no piece moves
    await page.waitForFunction(() => !document.querySelector('cg-board piece.anim'), null, { timeout: 5000 }).catch(() => {});
    const a = centre(box, move.orig, 10), b = centre(box, move.dest, 10);
    await page.mouse.click(a.x, a.y);
    await page.waitForTimeout(150);
    await page.mouse.click(b.x, b.y);
    const t0 = Date.now();
    await page.waitForFunction(n => window.lidraughtsLocalPlay.game().sans.length >= n + 2 || window.lidraughtsLocalPlay.game().over, before, { timeout: 30000 })
      .catch(async () => fail(`rún did not reply within 30 s (after ${before} plies, move ${move.orig}-${move.dest}, now ${await page.evaluate(() => window.lidraughtsLocalPlay.game().sans.join(' '))})`));
    times.push((Date.now() - t0) / 1000);
  }
  await browser.close();
  if (!times.length) fail('the game ended before the first reply was timed');
  console.log('reply times (s): ' + times.map(t => t.toFixed(1)).join(', '));
  const slow = times.filter(t => t > LIMIT_S);
  if (slow.length) fail(`replies took more than ${LIMIT_S} s with a 1 s cap: ${slow.join(', ')}`);
  if (errors.length) fail('console errors: ' + JSON.stringify(errors.slice(0, 5)));
  console.log('OK: replies within ' + LIMIT_S + ' s at depth 16 with a 1 s cap, no console errors');
})().catch(e => fail(e.message));
