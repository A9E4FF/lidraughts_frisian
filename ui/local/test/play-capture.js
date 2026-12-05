/*
 * Multi-capture test of the local site's play page (task L4 follow-up): starts from a position where rún (White)
 * must take two pieces in one move (34x25x23, the only capture there). The round page must show the whole
 * capture on the board straight away: 26 pieces left (28 minus the two taken), no ghost pieces, and the
 * capturing piece on 23. Before the fix the board showed only the first jump until the user went back and forth.
 *
 * Usage: node ui/local/test/play-capture.js [siteDir]. Needs the `playwright` package with Chromium.
 */
const path = require('path');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../../..');
const siteDir = path.resolve(root, process.argv[2] || 'dist/local-site');
const FEN = 'W:W32,34,36,38,39,41,44,45,46,47,48,49,50:B1,2,3,4,5,6,7,9,10,13,14,16,21,24,30:H0:F14:+0+0';

function fail(msg) { console.error('FAIL: ' + msg); process.exit(1); }

// centre of a field on the board (as in play.js): white at the bottom has field 1 at the top left
function centre(box, n, size, flip) {
  const perRow = size / 2, sq = box.width / size;
  const row = Math.floor((n - 1) / perRow), col = 2 * ((n - 1) % perRow) + (row % 2 === 0 ? 1 : 0);
  let x = (col + 0.5) * sq, y = (row + 0.5) * sq;
  if (flip) { x = box.width - x; y = box.height - y; }
  return { x: box.x + x, y: box.y + y };
}

(async () => {
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 1280, height: 900 } });
  const errors = [];
  page.on('pageerror', e => errors.push('pageerror: ' + e.message));
  page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
  await page.goto('file://' + path.join(siteDir, 'play.html') + '?variant=frisian&colour=black&depth=4&seconds=1&fen=' + encodeURIComponent(FEN));
  await page.waitForSelector('cg-board piece');
  // rún answers at once: wait until its capture is in the game, then give the round page time to show it
  await page.waitForFunction(() => window.lidraughtsLocalPlay.game().sans.length >= 1, null, { timeout: 30000 })
    .catch(() => fail('rún did not play its capture'));
  await page.waitForTimeout(800);
  const shown = await page.evaluate(() => ({
    sans: window.lidraughtsLocalPlay.game().sans.slice(),
    pieces: document.querySelectorAll('cg-board piece').length,
    ghosts: document.querySelectorAll('cg-board piece[class*="ghost"]').length
  }));
  if (shown.sans.join(' ') !== '34x23') fail(`rún played ${shown.sans.join(' ')}, expected 34x23`);
  if (shown.ghosts) fail(`${shown.ghosts} ghost piece(s) left on the board after the capture`);
  if (shown.pieces !== 26) fail(`the board shows ${shown.pieces} pieces after the capture, expected 26`);

  // The human side: White plays the same capture by clicking 34 and then 23 on the round page's board.
  // Before the fix the round's two squares were sent alone and the rules refused them (not one jump).
  const humanPage = await browser.newPage({ viewport: { width: 1280, height: 900 } });
  const humanErrors = [];
  humanPage.on('pageerror', e => humanErrors.push('pageerror: ' + e.message));
  humanPage.on('console', m => { if (m.type() === 'error') humanErrors.push(m.text()); });
  await humanPage.goto('file://' + path.join(siteDir, 'play.html') + '?variant=frisian&colour=white&depth=4&seconds=1&fen=' + encodeURIComponent(FEN));
  await humanPage.waitForSelector('cg-board piece');
  await humanPage.waitForFunction(() => window.lidraughtsLocalPlay.game().turn === window.lidraughtsLocalPlay.game().human, null, { timeout: 30000 })
    .catch(() => fail('the human side never had the move'));
  const box = await humanPage.locator('.round__app cg-board').first().boundingBox();
  const a = centre(box, 34, 10, false), b = centre(box, 23, 10, false);
  await humanPage.mouse.click(a.x, a.y);
  await humanPage.waitForTimeout(150);
  await humanPage.mouse.click(b.x, b.y);
  await humanPage.waitForFunction(() => window.lidraughtsLocalPlay.game().sans.length >= 1, null, { timeout: 5000 })
    .catch(() => fail('the human capture 34x23 was not played'));
  const human = await humanPage.evaluate(() => window.lidraughtsLocalPlay.game().sans.slice());
  await browser.close();
  if (human[0] !== '34x23') fail(`the human's first move is ${human[0]}, expected 34x23`);
  if (errors.length || humanErrors.length) fail('console errors: ' + JSON.stringify(errors.concat(humanErrors).slice(0, 5)));
  console.log('OK: rún plays the whole capture 34x23 (26 pieces, no ghosts), and the human can play it by clicking 34 then 23; no console errors');
})().catch(e => fail(e.message));
