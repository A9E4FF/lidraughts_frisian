/*
 * Play test of the local site (task L4): for each variant, opens dist/local-site/index.html from file://,
 * starts a game against rún with the play panel, plays the human side with the first legal move and
 * waits for rún's replies, until the game ends or a ply cap is reached. Checks the console and the result.
 *
 * Usage: node ui/local/test/play.js [siteDir] [screenshotDir] [variant ...]
 * Env: PLIES (ply cap per game, default 16). Needs the `playwright` package with Chromium.
 */
const path = require('path');
const fs = require('fs');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../../..');
const siteDir = path.resolve(root, process.argv[2] || 'dist/local-site');
const shotDir = path.resolve(root, process.argv[3] || 'dist/local-site-screenshots');
const only = process.argv.slice(4);
const cap = parseInt(process.env.PLIES || '16', 10);
// each game gets at most 5 minutes in total (the wait for rún's reply is cut short at the deadline)
const BUDGET_MS = 5 * 60 * 1000;
let deadline = 0;
const left = () => Math.max(1000, deadline - Date.now());
// human colour per variant: frisian8 also checks the random opening (rún moves first)
const games = [['frisian8', 'black'], ['frisian10', 'white'], ['frisian12', 'white'], ['maleys10', 'white']]
  .filter(g => !only.length || only.includes(g[0]));

(async () => {
  fs.mkdirSync(shotDir, { recursive: true });
  const browser = await chromium.launch();
  let failed = false;
  for (const [key, human] of games) {
    deadline = Date.now() + BUDGET_MS;
    const page = await browser.newPage({ viewport: { width: 1280, height: 900 } });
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
    await page.selectOption('.local-play select[name=colour]', human);
    await page.selectOption('.local-play select[name=depth]', '4');
    await page.selectOption('.local-play select[name=seconds]', '2');
    await page.click('.local-play button.new-game');
    await page.waitForFunction(() => window.lidraughts.localAnalyse && window.lidraughts.localAnalyse.ctrl().practice, null, { timeout: 60000 });

    const t0 = Date.now();
    let plies = 0, over = false;
    while (plies < cap && !over && Date.now() < deadline) {
      // human: first legal move
      await page.waitForFunction(h => {
        const c = window.lidraughts.localAnalyse.ctrl();
        return c.gameOver() || c.node.threefold || (c.turnColor() === h && c.draughtsground.state.movable.dests && Object.keys(c.draughtsground.state.movable.dests).length > 0);
      }, human, { timeout: left() }).catch(() => problems.push('human turn not reached'));
      over = await page.evaluate(() => { const c = window.lidraughts.localAnalyse.ctrl(); return !!(c.gameOver() || c.node.threefold); });
      if (over) break;
      const ply0 = await page.evaluate(() => window.lidraughts.localAnalyse.ctrl().node.ply);
      const moved = await page.evaluate(() => {
        const c = window.lidraughts.localAnalyse.ctrl(), d = c.draughtsground.state.movable.dests || {};
        const o = Object.keys(d)[0];
        if (o === undefined) return false; // no move for the human: the game has ended
        // a capture: play the longest uci, a whole multi-capture (a shorter one leaves a ghost piece mid-capture)
        if (c.node.destsUci && c.node.destsUci.length) {
          const full = c.node.destsUci.reduce((a, b) => (b.length > a.length ? b : a));
          c.playUci(full);
        }
        else c.sendMove(o, d[o][0]);
        return true;
      });
      if (!moved) { over = true; break; }
      // a multi-capture may need more clicks: while it is still the human's turn, keep finishing it
      for (let k = 0; k < 12; k++) {
        const more = await page.waitForFunction(h => {
          const c = window.lidraughts.localAnalyse.ctrl();
          return c.gameOver() || c.turnColor() !== h || (c.draughtsground.state.movable.dests && Object.keys(c.draughtsground.state.movable.dests).length > 0);
        }, human, { timeout: left() }).then(() => true, () => false);
        if (!more) break;
        const again = await page.evaluate(h => {
          const c = window.lidraughts.localAnalyse.ctrl();
          if (c.gameOver() || c.turnColor() !== h) return false;
          const d = c.draughtsground.state.movable.dests || {}, o = Object.keys(d)[0];
          if (o === undefined) return false;
          if (c.node.destsUci && c.node.destsUci.length) c.playUci(c.node.destsUci.reduce((a, b) => (b.length > a.length ? b : a)));
          else c.sendMove(o, d[o][0]);
          return true;
        }, human);
        if (!again) break;
        await page.waitForTimeout(300);
      }
      console.log(`${key}: human move ${plies + 1}, ply ${ply0} -> ${ply0 + 1}`);
      plies++;
      // rún: its reply (or the end of the game)
      await page.waitForFunction(p => {
        const c = window.lidraughts.localAnalyse.ctrl();
        return c.node.ply > p + 1 || c.gameOver() || c.node.threefold;
      }, ply0, { timeout: left() }).catch(async () => {
        const d = await page.evaluate(() => { const c = window.lidraughts.localAnalyse.ctrl(); const e = c.node.ceval;
          return { ply: c.node.ply, turn: c.turnColor(), fen: c.node.fen, ceval: !!c.ceval.enabled(), depth: e && e.depth, maxDepth: e && e.maxDepth, millis: e && e.millis, pv: e && e.pvs && e.pvs[0].moves.slice(0, 4), practice: !!c.practice }; });
        problems.push(`${key}: no reply from rún before the 5-minute cap: ${JSON.stringify(d)}`);
      });
      over = await page.evaluate(() => { const c = window.lidraughts.localAnalyse.ctrl(); return !!(c.gameOver() || c.node.threefold); });
      if (over) break;
      plies++;
    }
    const result = await page.evaluate(() => {
      const c = window.lidraughts.localAnalyse.ctrl();
      return { ply: c.node.ply, over: c.gameOver() || (c.node.threefold ? 'threefold' : null), turn: c.turnColor() };
    });
    const feedback = (await page.textContent('.practice-box .feedback').catch(() => '')).trim();
    console.log(`${key}: ${result.ply} plies in ${((Date.now() - t0) / 1000).toFixed(0)} s | over=${result.over} | box "${feedback}"`);
    await page.screenshot({ path: path.join(shotDir, `play-${key}.png`), scale: 'device' }).catch(() => {});
    if (problems.length) { failed = true; console.log(problems.map(p => '  ' + p).join('\n')); }
    await page.close();
  }
  await browser.close();
  process.exit(failed ? 1 : 0);
})().catch(e => { console.error(e); process.exit(1); });
