/*
 * Smoke test of the local site (task L2): opens dist/local-site/index.html from file:// in headless
 * Chromium, plays three moves on the analysis board (the third one a capture) by clicking squares,
 * and checks the move list, the FEN box and the console.
 *
 * Usage: node ui/local/test/smoke.js [siteDir] [screenshotDir]
 * Needs the `playwright` package (any recent version) with a Chromium build.
 */
const path = require('path');
const fs = require('fs');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../../..');
const siteDir = path.resolve(root, process.argv[2] || 'dist/local-site');
const shotDir = path.resolve(root, process.argv[3] || 'dist/local-site-screenshots');
const url = process.env.LOCAL_SITE_URL || ('file://' + path.join(siteDir, 'index.html'));

// Frisian 10x10: 1. 32-28 19-23 2. 28x19 (white takes on 23)
const moves = [['32', '28'], ['19', '23'], ['28', '19']];
const expectedSans = ['32-28', '19-23', '28x19'];

function fail(msg) {
  console.error('FAIL: ' + msg);
  process.exitCode = 1;
}

// centre of field n on a 10x10 board seen from white (field 1 = top row, second column)
function squareCenter(box, n, size) {
  const perRow = size / 2, row = Math.floor((n - 1) / perRow);
  const col = 2 * ((n - 1) % perRow) + (row % 2 === 0 ? 1 : 0);
  const sq = box.width / size;
  return { x: box.x + (col + 0.5) * sq, y: box.y + (row + 0.5) * sq };
}

(async () => {
  fs.mkdirSync(shotDir, { recursive: true });
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 1280, height: 800 } });
  const problems = [];
  page.on('console', m => {
    if (m.type() === 'error' || m.type() === 'warning') problems.push(`console.${m.type()}: ${m.text()}`);
  });
  page.on('pageerror', e => problems.push('page error: ' + e.message));
  page.on('requestfailed', r => {
    // web fonts come from fonts.gstatic.com, as on the server; offline that is not an error of the page
    if (!/fonts\.gstatic\.com/.test(r.url())) problems.push(`request failed: ${r.url()} ${r.failure() && r.failure().errorText}`);
  });

  await page.goto(url);
  await page.waitForSelector('main.analyse cg-board piece');
  await page.waitForSelector('.analyse__underboard__fen');
  await page.waitForTimeout(500);
  await page.screenshot({ path: path.join(shotDir, '1-start.png') });

  const startFen = await page.inputValue('.analyse__underboard__fen');
  const variant = await page.textContent('.analyse__side .mselect__label');
  console.log('variant:', variant.trim(), '| start FEN:', startFen);

  const box = await page.locator('main.analyse cg-board').boundingBox();
  for (const [orig, dest] of moves) {
    const before = await page.locator('.tview2 move').count();
    for (const sq of [orig, dest]) {
      const p = squareCenter(box, parseInt(sq, 10), 10);
      await page.mouse.click(p.x, p.y);
      await page.waitForTimeout(150);
    }
    await page.waitForFunction(n => document.querySelectorAll('.tview2 move').length > n, before, { timeout: 5000 })
      .catch(() => fail(`move ${orig}-${dest} did not appear in the move list`));
    await page.waitForTimeout(400);
  }

  const sans = await page.$$eval('.tview2 move san', els => els.map(e => e.textContent.trim()));
  console.log('move list:', sans.join(' '));
  if (JSON.stringify(sans) !== JSON.stringify(expectedSans)) fail(`move list ${JSON.stringify(sans)}, expected ${JSON.stringify(expectedSans)}`);

  const fen = await page.inputValue('.analyse__underboard__fen');
  const expectedFen = await page.evaluate(([v, moves]) => {
    let fen = DraughtsRules.initialFen(v);
    for (const [o, d] of moves) fen = DraughtsRules.move(v, fen, o, d, '').node.fen;
    return fen;
  }, ['frisian', moves]);
  console.log('FEN after the moves:', fen);
  if (fen !== expectedFen) fail(`FEN ${fen}, expected ${expectedFen}`);
  const pieces = await page.locator('main.analyse cg-board piece').count();
  if (pieces !== 39) fail(`${pieces} pieces on the board after one capture, expected 39`);

  await page.screenshot({ path: path.join(shotDir, '2-after-capture.png') });

  // the variant menu is the server's mselect: open it for a screenshot
  await page.click('.analyse__side .mselect__label');
  await page.waitForTimeout(300);
  await page.screenshot({ path: path.join(shotDir, '3-variant-menu.png') });

  await browser.close();
  if (problems.length) problems.forEach(p => fail(p));
  if (!process.exitCode) console.log('OK: three moves including a capture, no console errors');
})().catch(e => {
  console.error(e);
  process.exit(1);
});
