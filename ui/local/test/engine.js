/*
 * Engine test of the local site (task R3): for every variant, opens dist/local-site/index.html from file://
 * in headless Chromium, switches the engine on with the analysis board's own toggle, waits for an evaluation
 * from rún, plays a move and waits for the next one, and checks the console.
 *
 * Usage: node ui/local/test/engine.js [siteDir] [screenshotDir] [variant ...]
 * Needs the `playwright` package with Chromium. rún's Maleys search is very slow from the start position
 * (engine side), so Maleys only has to reach a shallow depth.
 */
const path = require('path');
const fs = require('fs');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../../..');
const siteDir = path.resolve(root, process.argv[2] || 'dist/local-site');
const shotDir = path.resolve(root, process.argv[3] || 'dist/local-site-screenshots');
const only = process.argv.slice(4);
const variants = [['frisian8', 8, 'frisian8'], ['frisian', 10, 'frisian10'], ['frisian12', 12, 'frisian12'], ['maleys', 10, 'maleys10']]
  .filter(v => !only.length || only.includes(v[0]));

function squareCenter(box, n, size) {
  const perRow = size / 2, row = Math.floor((n - 1) / perRow);
  const col = 2 * ((n - 1) % perRow) + (row % 2 === 0 ? 1 : 0);
  const sq = box.width / size;
  return { x: box.x + (col + 0.5) * sq, y: box.y + (row + 0.5) * sq };
}

(async () => {
  fs.mkdirSync(shotDir, { recursive: true });
  const browser = await chromium.launch();
  for (const [key, size] of variants) {
    const page = await browser.newPage({ viewport: { width: 1280, height: 800 } });
    const problems = [];
    page.on('console', m => {
      if (m.type() === 'error' || m.type() === 'warning') problems.push(`console.${m.type()}: ${m.text()}`);
    });
    page.on('pageerror', e => problems.push('page error: ' + e.message));
    page.on('requestfailed', r => {
      if (!/fonts\.gstatic\.com/.test(r.url())) problems.push(`request failed: ${r.url()}`);
    });
    await page.goto('file://' + path.join(siteDir, 'index.html') + '?variant=' + key);
    await page.waitForSelector('main.analyse cg-board piece');
    await page.evaluate(() => { try { localStorage.removeItem('client-eval-enabled'); } catch (e) {} });
    await page.click('label[for=analyse-toggle-ceval]');

    const depthOf = () => page.evaluate(() => {
      const el = document.querySelector('.ceval .engine, .ceval'); // text like "depth 12/16"
      const m = el && /depth\s+(\d+)/i.exec(el.textContent);
      return m ? parseInt(m[1], 10) : 0;
    });
    const wanted = key === 'maleys' ? 4 : 8;
    const t0 = Date.now();
    await page.waitForFunction(w => {
      const el = document.querySelector('.ceval');
      const m = el && /depth\s+(\d+)/i.exec(el.textContent);
      return m && parseInt(m[1], 10) >= w;
    }, wanted, { timeout: 240000 }).catch(() => problems.push(`${key}: no evaluation of depth ${wanted} within 4 minutes`));
    const name = await page.textContent('.ceval .engine').catch(() => '');
    const pv = await page.textContent('.pv_box .pv').catch(() => '');
    console.log(`${key}: depth ${await depthOf()} after ${((Date.now() - t0) / 1000).toFixed(1)} s | engine "${(name || '').trim()}" | pv ${(pv || '').trim().slice(0, 60)}`);
    if (!/rún/.test(name || '')) problems.push(`${key}: engine label is "${name}"`);
    if (/Scan/.test(await page.textContent('body'))) problems.push(`${key}: the page still says Scan`);
    await page.screenshot({ path: path.join(shotDir, `engine-${key}.png`) });

    // play the engine's first move on the board; the evaluation must follow
    const first = await page.evaluate(() => {
      const pv = document.querySelector('.pv_box .pv');
      const m = pv && /\d+\.\s*(\d+)-(\d+)/.exec(pv.textContent);
      return m ? [m[1], m[2]] : null;
    });
    if (first) {
      const box = await page.locator('main.analyse cg-board').boundingBox();
      for (const sq of first) {
        const p = squareCenter(box, parseInt(sq, 10), size);
        await page.mouse.click(p.x, p.y);
        await page.waitForTimeout(200);
      }
      await page.waitForTimeout(500);
      const moves = await page.locator('.tview2 move').count();
      if (!moves) problems.push(`${key}: the engine's move ${first.join('-')} could not be played`);
      else await page.waitForFunction(() => {
        const el = document.querySelector('.ceval');
        const m = el && /depth\s+(\d+)/i.exec(el.textContent);
        return m && parseInt(m[1], 10) >= 3;
      }, null, { timeout: 120000 }).catch(() => problems.push(`${key}: no evaluation after playing a move`));
    } else problems.push(`${key}: could not read the engine's move`);
    await page.screenshot({ path: path.join(shotDir, `engine-${key}-2.png`) });
    await page.close();
    problems.forEach(p => { console.error('FAIL: ' + p); process.exitCode = 1; });
  }
  await browser.close();
  if (!process.exitCode) console.log('OK: rún analyses all tested variants from file://');
})().catch(e => { console.error(e); process.exit(1); });
