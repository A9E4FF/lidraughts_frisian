/*
 * Computer analysis test of the local site: opens dist/local-site/index.html from file://, plays three
 * moves (with a capture) by clicking the board, presses lidraughts' own "Request a computer analysis"
 * button and waits for rún to look at every position. Checks that every mainline node got an
 * evaluation, that the board has the per-colour summary, that lidraughts' advantage chart (Highcharts)
 * was drawn, and that the console stayed clean.
 *
 * Usage: node ui/local/test/analysis.js [siteDir] [screenshotDir]. Needs the `playwright` package with Chromium.
 */
const path = require('path');
const fs = require('fs');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../../..');
const siteDir = path.resolve(root, process.argv[2] || 'dist/local-site');
const shotDir = path.resolve(root, process.argv[3] || 'dist/local-site-screenshots');
const url = process.env.LOCAL_SITE_URL || ('file://' + path.join(siteDir, 'index.html'));
const moves = [['32', '28'], ['19', '23'], ['28', '19']];

function fail(msg) {
  console.error('FAIL: ' + msg);
  process.exit(1);
}

function squareCenter(box, n, size) {
  const perRow = size / 2, row = Math.floor((n - 1) / perRow);
  const col = 2 * ((n - 1) % perRow) + (row % 2 === 0 ? 1 : 0);
  const sq = box.width / size;
  return { x: box.x + (col + 0.5) * sq, y: box.y + (row + 0.5) * sq };
}

(async () => {
  fs.mkdirSync(shotDir, { recursive: true });
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 1280, height: 900 } });
  const errors = [];
  page.on('pageerror', e => errors.push('pageerror: ' + e.message));
  page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
  await page.goto(url);
  await page.waitForSelector('main.analyse cg-board piece');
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

  await page.click('form.future-game-analysis button');
  await page.waitForFunction(() => window.lidraughts.localAnalyse.ctrl().data.analysis, null, { timeout: 120000 })
    .catch(() => fail('no analysis within two minutes'));
  await page.waitForFunction(() => document.querySelectorAll('#acpl-chart svg').length > 0, null, { timeout: 20000 })
    .catch(() => fail('the advantage chart was not drawn'));

  const r = await page.evaluate(() => {
    const ctrl = window.lidraughts.localAnalyse.ctrl();
    const evals = [];
    let n = ctrl.tree.root;
    evals.push(n.eval);
    while (n.children && n.children[0]) { n = n.children[0]; evals.push(n.eval); }
    return { evals, analysis: ctrl.data.analysis };
  });
  if (r.evals.length !== moves.length + 1) fail(`expected ${moves.length + 1} mainline nodes, got ${r.evals.length}`);
  r.evals.forEach((e, i) => { if (!e || typeof e.cp !== 'number') fail(`node ${i} has no evaluation`); });
  for (const color of ['white', 'black']) {
    const s = r.analysis[color];
    ['acpl', 'inaccuracy', 'mistake', 'blunder'].forEach(k => { if (typeof s[k] !== 'number') fail(`analysis.${color}.${k} is not a number`); });
  }
  await page.screenshot({ path: path.join(shotDir, 'analysis.png') });
  await browser.close();
  if (errors.length) fail('console errors: ' + JSON.stringify(errors.slice(0, 5)));
  console.log('evals (cp): ' + r.evals.map(e => e.cp).join(', '));
  console.log('OK: every position evaluated, summary per colour, advantage chart drawn, no console errors');
})().catch(e => fail(e.message));
