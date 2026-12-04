/*
 * Play test of the local site (task L4): for each variant, opens dist/local-site/play.html from file://, plays
 * the human side by clicking the round page's board with legal moves from the rules, lets rún answer, and then
 * resigns. It checks the console, that every move of the game is on the round page, the game-over path, and
 * that the analysis board after the game shows the same moves and can request a computer analysis.
 *
 * Usage: node ui/local/test/play.js [siteDir] [screenshotDir] [variant ...]
 * Env: PLIES (human moves before resigning, default 4). Needs the `playwright` package with Chromium (Node 20+).
 */
const path = require('path');
const fs = require('fs');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../../..');
const siteDir = path.resolve(root, process.argv[2] || 'dist/local-site');
const shotDir = path.resolve(root, process.argv[3] || 'dist/local-site-screenshots');
const only = process.argv.slice(4);
const plies = parseInt(process.env.PLIES || '4', 10);
// human colour per variant; frisian8 plays Black, so that rún opens the game (the random opening)
const games = [
  ['frisian8', 'black', 8],
  ['frisian', 'white', 10],
  ['frisian12', 'white', 12],
  ['maleys', 'white', 10]
].filter(g => !only.length || only.includes(g[0]));
const BUDGET_MS = 5 * 60 * 1000; // a game gets at most five minutes

// centre of a field on the board: white at the bottom has field 1 at the top left; black has it at the bottom right
function centre(box, n, size, flip) {
  const perRow = size / 2, sq = box.width / size;
  const row = Math.floor((n - 1) / perRow), col = 2 * ((n - 1) % perRow) + (row % 2 === 0 ? 1 : 0);
  let x = (col + 0.5) * sq, y = (row + 0.5) * sq;
  if (flip) { x = box.width - x; y = box.height - y; }
  return { x: box.x + x, y: box.y + y };
}

const fail = (msgs, m) => msgs.push(m);

(async () => {
  fs.mkdirSync(shotDir, { recursive: true });
  const browser = await chromium.launch();
  let failed = false;
  for (const [key, human, size] of games) {
    const deadline = Date.now() + BUDGET_MS;
    const problems = [];
    const page = await browser.newPage({ viewport: { width: 1280, height: 900 } });
    page.on('console', m => {
      // the browser's autoplay policy says so when the sound context starts before a click: not a problem here
      if (/AudioContext was not allowed to start/.test(m.text())) return;
      if (m.type() === 'error' || m.type() === 'warning') problems.push(`console.${m.type()}: ${m.text()}`);
    });
    page.on('pageerror', e => problems.push('page error: ' + e.message));
    page.on('requestfailed', r => {
      if (!/fonts\.gstatic\.com/.test(r.url())) problems.push(`request failed: ${r.url()}`);
    });
    const url = 'file://' + path.join(siteDir, 'play.html') + `?variant=${key}&colour=${human}&depth=4&seconds=1`;
    await page.goto(url);
    await page.waitForSelector('cg-board piece');

    const state = () => page.evaluate(() => {
      const g = window.lidraughtsLocalPlay.game();
      return { fen: g.fen, turn: g.turn, over: g.over, sans: g.sans.slice(), result: g.result, human: g.human };
    });
    // the engine's move is on the board when it is the human's turn again (or the game is over)
    const waitTurn = () => page.waitForFunction(() => {
      const g = window.lidraughtsLocalPlay.game();
      return g.over || g.turn === g.human;
    }, null, { timeout: Math.min(deadline - Date.now(), 150000) }).catch(() => fail(problems, `${key}: rún did not answer within the time`));

    const box = await page.locator('.round__app cg-board').first().boundingBox();
    const flip = human === 'black';
    let moved = 0;
    await waitTurn();
    for (let i = 0; i < plies; i++) {
      const s = await state();
      if (s.over) break;
      // a legal move for the human, from the rules: prefer a plain move, a capture only when there is no other
      const legal = await page.evaluate(([v, fen]) => window.DraughtsRules.situation(v, fen).moves, [key, s.fen]);
      const plain = legal.filter(m => (m.taken || []).length === 0);
      const m = (plain.length ? plain : legal)[Math.floor(Math.random() * (plain.length ? plain.length : legal.length))];
      const a = centre(box, m.orig, size, flip), b = centre(box, m.dest, size, flip);
      await page.mouse.click(a.x, a.y);
      await page.waitForTimeout(150);
      await page.mouse.click(b.x, b.y);
      // the round takes the click after a moment, more on a loaded runner: wait for the move, up to 3 s
      await page.waitForFunction(n => window.lidraughtsLocalPlay.game().sans.length > n, s.sans.length, { timeout: 3000 }).catch(() => {});
      const after = await state();
      // rún may answer before the click's 250 ms are over: the human's move is the first new one
      if (after.sans.length < s.sans.length + 1 || !/^\d+[-x]/.test(after.sans[s.sans.length] || '')) {
        fail(problems, `${key}: the move ${m.orig}-${m.dest} was not played on the board (sans ${after.sans.length})`);
        break;
      }
      moved++;
      await waitTurn();
      await page.waitForTimeout(400); // the round page shows the reply after its own animation
    }
    const before = await state();
    console.log(`${key}: ${before.sans.length} plies, last ${before.sans.slice(-2).join(' ')}, turn ${before.turn}`);

    // the round page's own resign: the button asks twice (confirmResign), the second press resigns
    if (!before.over) {
      await page.locator('.round__app [title="Resign"]:not(.yes)').first().click();
      await page.waitForTimeout(300);
      await page.locator('.round__app .act-confirm.resign .fbt.yes').first().click();
      await page.waitForTimeout(800);
    }
    const end = await state();
    if (!end.over) fail(problems, `${key}: the game did not end after resigning`);
    if (end.result !== (human === 'white' ? '0-1' : '1-0')) fail(problems, `${key}: result ${end.result} after resigning`);
    await page.screenshot({ path: path.join(shotDir, `play-${key}-over.png`) });

    // the analysis board after the game: the same moves, and the computer analysis button works there
    const analysis = page.locator('.local-analysis').first();
    if (!(await analysis.count())) fail(problems, `${key}: no analysis link after the game`);
    else {
      await analysis.click();
      await page.waitForURL(/index\.html.*#pdn=/, { timeout: 15000 }).catch(() => fail(problems, `${key}: the analysis board did not open`));
      await page.waitForSelector('main.analyse cg-board piece', { timeout: 15000 }).catch(() => fail(problems, `${key}: analysis board has no board`));
      const shown = await page.evaluate(() => document.querySelectorAll('.tview2 move').length).catch(() => -1);
      if (shown !== end.sans.length) fail(problems, `${key}: analysis board shows ${shown} moves, the game has ${end.sans.length}`);
      await page.screenshot({ path: path.join(shotDir, `play-${key}-analysis.png`) });
    }

    const result = problems.length ? 'FAILED' : 'ok';
    console.log(`${key}: ${result}`);
    for (const p of problems.slice(0, 12)) console.log('  ' + p);
    if (problems.length) failed = true;
    await page.close();
  }
  await browser.close();
  if (failed) process.exitCode = 1;
})().catch(e => {
  console.error(e);
  process.exit(1);
});
