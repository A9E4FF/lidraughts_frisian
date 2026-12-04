/*
 * Computer analysis test of the local site: opens dist/local-site/index.html from file://, plays three
 * moves (with a capture) by clicking the board, presses lidraughts' own "Request a computer analysis"
 * button and waits for rún to look at every position. Checks that every mainline node got an
 * evaluation, that the board has the per-colour summary, that lidraughts' advantage chart (Highcharts)
 * was drawn, and that the console stayed clean. Also checks the layout of the result: the summary's two
 * tables and the "Learn from your mistakes" button do not overlap, the chart fills lidraughts' panel,
 * "Learn from your mistakes" opens the board's retrospection with English text, and a move added afterwards
 * brings the request button back (the chart shows the analysed game only).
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

  // the summary: two tables with the button between them, none of them on top of another
  const boxes = await page.evaluate(() => [].map.call(document.querySelectorAll('.advice-summary table, .advice-summary .button'), e => {
    const r = e.getBoundingClientRect();
    return { name: e.tagName.toLowerCase() + (e.classList.contains('button') ? '.button' : ''), x: r.left, y: r.top, w: r.width, h: r.height };
  }));
  if (boxes.map(b => b.name).join() !== 'table,a.button,table') fail('the summary should hold table, button, table, got ' + boxes.map(b => b.name).join());
  boxes.forEach(b => { if (!(b.w > 0 && b.h > 0)) fail(`summary ${b.name} has no size`); });
  for (let i = 0; i < boxes.length; i++) for (let j = i + 1; j < boxes.length; j++) {
    const a = boxes[i], b = boxes[j];
    if (a.x < b.x + b.w - 1 && b.x < a.x + a.w - 1 && a.y < b.y + b.h - 1 && b.y < a.y + a.h - 1)
      fail(`summary overlap: ${a.name} (${Math.round(a.y)}..${Math.round(a.y + a.h)}) and ${b.name} (${Math.round(b.y)}..${Math.round(b.y + b.h)})`);
  }
  // the chart fills lidraughts' panel of the computer analysis (240px on wide screens)
  const heights = await page.evaluate(() => ({
    chart: document.getElementById('acpl-chart').offsetHeight,
    panel: document.querySelector('.analyse__underboard__panels > .computer-analysis').offsetHeight
  }));
  if (heights.chart !== heights.panel || heights.chart < 200 || heights.chart > 300) fail('chart height ' + JSON.stringify(heights));

  // "Learn from your mistakes": the board's retrospection, with English text (not the translation keys)
  await page.click('.advice-summary .button');
  await page.waitForSelector('.retro-box', { timeout: 5000 }).catch(() => fail('Learn from your mistakes did not open'));
  const retroText = await page.innerText('.retro-box');
  if (!/Learn from your mistakes/.test(retroText) || /[a-z][A-Z]/.test(retroText)) fail('retrospection text: ' + JSON.stringify(retroText));
  await page.screenshot({ path: path.join(shotDir, 'analysis-retro.png') });
  await page.click('.advice-summary .button');
  await page.waitForFunction(() => !document.querySelector('.retro-box'), null, { timeout: 5000 }).catch(() => fail('retrospection did not close'));

  // a move added to the game: the chart no longer matches it, the request button is back
  const dests = await page.evaluate(() => {
    const out = [], d = window.lidraughts.localAnalyse.ctrl().draughtsground.state.movable.dests;
    if (d.forEach) d.forEach((v, k) => out.push([k, v]));
    else for (const k in d) out.push([k, d[k]]);
    return out;
  });
  if (!dests.length) fail('no legal move after the analysis');
  const plies = await page.locator('.tview2 move').count();
  for (const n of [dests[0][0], dests[0][1][0]]) {
    const p = squareCenter(box, parseInt(n, 10), 10);
    await page.mouse.click(p.x, p.y);
    await page.waitForTimeout(150);
  }
  await page.waitForFunction(n => document.querySelectorAll('.tview2 move').length > n, plies, { timeout: 5000 })
    .catch(() => fail('the extra move did not appear in the move list'));
  await page.waitForSelector('form.future-game-analysis button', { timeout: 5000 })
    .catch(() => fail('the request button did not come back after a move was added'));
  if (await page.locator('#acpl-chart').count()) fail('the chart stayed after a move was added');
  await browser.close();
  if (errors.length) fail('console errors: ' + JSON.stringify(errors.slice(0, 5)));
  console.log('evals (cp): ' + r.evals.map(e => e.cp).join(', '));
  console.log('OK: every position evaluated, summary without overlaps, advantage chart in its panel, retrospection opens, no console errors');
})().catch(e => fail(e.message));
