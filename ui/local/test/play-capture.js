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
  await browser.close();
  if (shown.sans.join(' ') !== '34x23') fail(`rún played ${shown.sans.join(' ')}, expected 34x23`);
  if (shown.ghosts) fail(`${shown.ghosts} ghost piece(s) left on the board after the capture`);
  if (shown.pieces !== 26) fail(`the board shows ${shown.pieces} pieces after the capture, expected 26`);
  if (errors.length) fail('console errors: ' + JSON.stringify(errors.slice(0, 5)));
  console.log('OK: the whole capture 34x23 is on the board (26 pieces, no ghosts), no console errors');
})().catch(e => fail(e.message));
