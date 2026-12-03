/*
 * Test of the board editor, the analysis board's PDN and FEN handling, and the round trip of a
 * game (task L3), for all four variants, from dist/local-site opened from disk (file://):
 *
 *  1. a game with a capture and a promotion is generated with DraughtsRules (seeded),
 *  2. the editor gets a position from the game (its FEN box), and its "Analysis" link opens it,
 *  3. on the analysis board one move of the game is played by clicking its two squares,
 *  4. the PDN is downloaded, opened again from the file picker, and its FEN is compared,
 *  5. the whole game is pasted into the PDN box, imported, exported and imported again,
 *     and the final FEN is compared with the one from the generator,
 *  6. no console errors on any page.
 *
 * Usage: node ui/local/test/editor-pdn.js [siteDir] [screenshotDir]
 * Needs the `playwright` package with a Chromium build (see the local-site job in ci.yml).
 */
const path = require('path');
const fs = require('fs');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../../..');
const siteDir = path.resolve(root, process.argv[2] || 'dist/local-site');
const shotDir = path.resolve(root, process.argv[3] || 'dist/local-site-screenshots');
const base = 'file://' + siteDir + '/';

const VARIANTS = (process.env.ONLY ? process.env.ONLY.split(',') : ['frisian', 'frisian8', 'frisian12', 'maleys']);
// the piotr alphabet (modules/draughts/src/main/Piotr.scala): one character per field
const PIOTR = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ!?()[]{}$@%&*+=^~|;`';

const problems = [];
function fail(msg) {
  console.error('FAIL: ' + msg);
  problems.push(msg);
  process.exitCode = 1;
}

// centre of field n on a board of `size` squares per row, seen from white (field 1 at the top)
function squareCenter(box, n, size) {
  const perRow = size / 2, row = Math.floor((n - 1) / perRow);
  const col = 2 * ((n - 1) % perRow) + (row % 2 === 0 ? 1 : 0);
  const sq = box.width / size;
  return { x: box.x + (col + 0.5) * sq, y: box.y + (row + 0.5) * sq };
}

// Runs in the browser (DraughtsRules is loaded there). Returns a game with a capture and a promotion.
// Only complete moves are played: a multi-capture (a jump that leaves the same side to move) is
// not chosen, so the game uses single jumps. The generator stops when no complete move is left.
function generateGame(args) {
  const R = window.DraughtsRules, PIOTR = args.piotr, key = args.key;
  const v = R.variants().find(x => x.key === key);
  let seed = args.seed;
  const rnd = () => { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed / 0x7fffffff; };
  const kings = fen => (fen.split(':').slice(1, 3).join(':').match(/K/g) || []).length;
  // the dests of a position: [{orig, dest}] as field numbers
  const options = fen => {
    const d = R.anaDests({ variant: key, fen, path: '', fullCapture: false }).d, out = [];
    d.dests.replace(/^#\d+ /, '').split(' ').forEach(tok => {
      for (let i = 1; tok && i < tok.length; i++)
        out.push({ orig: String(PIOTR.indexOf(tok[0]) + 1), dest: String(PIOTR.indexOf(tok[i]) + 1) });
    });
    return out;
  };
  let fen = v.initialFen, path = '';
  const start = fen, moves = [];
  let sawCapture = false, sawPromotion = false;
  for (let ply = 0; ply < 400; ply++) {
    if (sawCapture && sawPromotion && moves.length >= args.minPlies) break;
    // complete moves only: the side to move changes
    const complete = [];
    for (const o of options(fen)) {
      const resp = R.anaMove({ variant: key, fen, path, orig: o.orig, dest: o.dest, fullCapture: false });
      if (resp.t === 'node' && resp.d.node.fen.charAt(0) !== fen.charAt(0)) complete.push({ node: resp.d.node, orig: o.orig, dest: o.dest });
    }
    if (!complete.length) { args.debug && args.debug.push({ ply, fen, options: options(fen).length }); break; }
    const pick = complete[Math.floor(rnd() * complete.length)], node = pick.node;
    const capture = node.san.indexOf('x') >= 0; // the uci of a capture is not always written with x
    if (capture) sawCapture = true;
    if (kings(node.fen) > kings(fen)) sawPromotion = true;
    moves.push({ uci: node.uci, san: node.san, fen: node.fen, capture: capture, full: false, orig: pick.orig, dest: pick.dest });
    path += node.id;
    fen = node.fen;
  }
  const pdn = '[GameType "' + v.pdnGameType + '"]\n\n' + moves.map((m, i) =>
    (i % 2 === 0 ? (i / 2 + 1) + '. ' : '') + m.san).join(' ') + ' *';
  return { key, size: v.board.size[0], start, pdnGameType: v.pdnGameType, moves, pdn, finalFen: fen, sawCapture, sawPromotion };
}

// the FEN the analysis board shows after playing `orig`-`dest` from `fen`, as the adapter answers it
function expectedAfter(args) {
  const resp = window.DraughtsRules.anaMove({ variant: args.key, fen: args.fen, path: '', orig: args.orig, dest: args.dest, fullCapture: false });
  return resp.t === 'node' ? resp.d.node.fen : null;
}

// after a PDN was opened: the page's notice (if it has one) and the number of moves in the list
async function settle(page, label) {
  await page.waitForTimeout(800);
  const notice = await page.$$eval('.local-notice', e => e.map(x => x.textContent));
  if (notice.length) fail(`${label}: ${notice.join(' | ')}`);
  return page.locator('.tview2 move').count();
}

(async () => {
  fs.mkdirSync(shotDir, { recursive: true });
  const browser = await chromium.launch();
  const context = await browser.newContext({ viewport: { width: 1280, height: 800 }, acceptDownloads: true });
  const page = await context.newPage();
  page.on('console', m => {
    if (m.type() === 'error' || m.type() === 'warning') problems.push(`console.${m.type()}: ${m.text()}`);
  });
  page.on('pageerror', e => problems.push('page error: ' + e.message));
  page.on('requestfailed', r => {
    if (!/fonts\.gstatic\.com/.test(r.url())) problems.push(`request failed: ${r.url()}`);
  });

  let seedBase = 7;
  for (const key of VARIANTS) {
    console.log(`--- ${key}`);
    const tag = key;
    // 1. the game, from the editor page (DraughtsRules loads there)
    await page.goto(base + 'editor.html?variant=' + key);
    await page.waitForSelector('.board-editor cg-board piece');
    // a random game ends early when only a multi-capture is left: try other seeds
    let game = null;
    for (let t = 0; t < 300 && !(game && game.sawCapture && game.sawPromotion); t++) {
      game = await page.evaluate(generateGame, { key, seed: seedBase++, minPlies: 14, piotr: PIOTR });
    }
    if (!game.sawCapture || !game.sawPromotion) fail(`${key}: generated game has capture=${game.sawCapture} promotion=${game.sawPromotion}`);
    console.log(`  game: ${game.moves.length} plies, last FEN ${game.finalFen.slice(0, 40)}...`);
    fs.writeFileSync(path.join(shotDir, `${tag}-fixture.pdn`), game.pdn);

    // a simple move (no capture) after ply 3, with the position before it as the mid position
    const k = game.moves.findIndex((m, i) => i >= 3 && !m.capture && !m.full);
    if (k < 0) { fail(`${key}: no simple move to play on the board`); continue; }
    const mid = k === 0 ? game.start : game.moves[k - 1].fen;
    const midParts = mid.split(':').slice(0, 3).join(':');
    // the editor passes on the board and the side to move only (as the server's editor does), so the
    // position on the analysis board, and the move from it, are computed from that 3-part FEN
    const expectedMid = await page.evaluate(expectedAfter, { key, fen: midParts, orig: game.moves[k].orig, dest: game.moves[k].dest });

    // 2. the editor: place the mid position through its FEN box, then open it in the analysis board
    const fenBox = page.locator('.copyables input.copyable:not([readonly])');
    await fenBox.fill(mid);
    await fenBox.press('Enter');
    await page.waitForURL(/editor\.html\?variant=/);
    await page.waitForSelector('.board-editor cg-board piece');
    const editorFen = await page.inputValue('.copyables input.copyable:not([readonly])');
    if (editorFen.split(':').slice(0, 3).join(':') !== midParts) fail(`${key}: editor FEN ${editorFen} is not the placed position`);
    await page.screenshot({ path: path.join(shotDir, `${tag}-1-editor.png`) });
    await page.locator('a.button', { hasText: /analysis/i }).first().click();
    await page.waitForURL(/index\.html\?variant=/);
    await page.waitForSelector('main.analyse cg-board piece');
    await page.waitForSelector('.analyse__underboard__fen');
    const startFen = await page.inputValue('.analyse__underboard__fen');
    if (startFen.split(':').slice(0, 3).join(':') !== midParts) fail(`${key}: analysis FEN ${startFen} is not the placed position`);

    // 3. play the game's move on the board
    const size = game.size;
    const box = await page.locator('main.analyse cg-board').boundingBox();
    const before = await page.locator('.tview2 move').count();
    for (const f of [game.moves[k].orig, game.moves[k].dest]) {
      const p = squareCenter(box, parseInt(f, 10), size);
      await page.mouse.click(p.x, p.y);
      await page.waitForTimeout(150);
    }
    await page.waitForFunction(n => document.querySelectorAll('.tview2 move').length > n, before, { timeout: 8000 })
      .catch(() => fail(`${key}: the move ${game.moves[k].san} did not appear`));
    await page.waitForTimeout(300);
    const afterMove = await page.inputValue('.analyse__underboard__fen');
    if (afterMove === startFen) {
      // the move did not happen: say what the board thinks is legal here, and keep a picture
      const dests = await page.evaluate(f => window.DraughtsRules.anaDests({ variant: 'frisian', fen: f, path: '', fullCapture: false }).d.dests, startFen);
      console.log(`  diagnostics: board FEN ${startFen}, dests ${dests}, clicked ${game.moves[k].orig}-${game.moves[k].dest}`);
      await page.screenshot({ path: path.join(shotDir, `${tag}-diagnostic.png`) });
    }
    if (expectedMid && afterMove !== expectedMid) fail(`${key}: FEN after the move ${afterMove}, expected ${expectedMid}`);
    await page.screenshot({ path: path.join(shotDir, `${tag}-2-analysis-move.png`) });

    // 4. download the PDN of this position, open the file again
    const [download] = await Promise.all([
      page.waitForEvent('download'),
      page.locator('.local-tools a', { hasText: /pdn/i }).click()
    ]);
    const downloaded = fs.readFileSync(await download.path(), 'utf8');
    if (downloaded.indexOf(`[GameType "${game.pdnGameType}"]`) < 0) fail(`${key}: downloaded PDN has no GameType ${game.pdnGameType}`);
    const savedPdn = path.join(shotDir, `${tag}-played.pdn`);
    fs.writeFileSync(savedPdn, downloaded);
    await page.locator('.local-tools input[type=file]').setInputFiles(savedPdn);
    await page.waitForURL(/#pdn=/);
    await settle(page, `${key} reopened`);
    const reopened = await page.inputValue('.analyse__underboard__fen');
    if (expectedMid && reopened !== expectedMid) fail(`${key}: reopened PDN shows ${reopened}, expected ${expectedMid}`);

    // 5. the whole game: paste the generated PDN into the PDN box and import it
    await page.goto(base + 'index.html?variant=' + key);
    await page.waitForSelector('.copyables .pdn textarea');
    await page.fill('.copyables .pdn textarea', game.pdn);
    await page.click('.copyables .pdn button');
    await page.waitForURL(/#pdn=/);
    await settle(page, `${key} imported`);
    const sans = await page.$$eval('.tview2 move san', els => els.map(e => e.textContent.trim()));
    if (sans.length !== game.moves.length) fail(`${key}: ${sans.length} moves in the list, expected ${game.moves.length}`);
    const finalFen = await page.inputValue('.analyse__underboard__fen');
    if (finalFen !== game.finalFen) fail(`${key}: imported game ends at ${finalFen}, expected ${game.finalFen}`);
    await page.screenshot({ path: path.join(shotDir, `${tag}-3-imported-game.png`) });

    // 6. export the whole game and import the file again
    const [fullDownload] = await Promise.all([
      page.waitForEvent('download'),
      page.locator('.local-tools a', { hasText: /pdn/i }).click()
    ]);
    const fullPath = path.join(shotDir, `${tag}-game.pdn`);
    fs.writeFileSync(fullPath, fs.readFileSync(await fullDownload.path()));
    await page.locator('.local-tools input[type=file]').setInputFiles(fullPath);
    await page.waitForURL(/#pdn=/);
    await settle(page, `${key} round trip`);
    const roundTrip = await page.$$eval('.tview2 move san', els => els.map(e => e.textContent.trim()));
    if (JSON.stringify(roundTrip) !== JSON.stringify(sans)) fail(`${key}: round trip moves ${roundTrip.join(' ')} differ from ${sans.join(' ')}`);
    const roundTripFen = await page.inputValue('.analyse__underboard__fen');
    if (roundTripFen !== game.finalFen) fail(`${key}: round trip ends at ${roundTripFen}, expected ${game.finalFen}`);
    console.log(`  OK: ${sans.length} plies, capture and promotion in the game, FENs match`);
  }

  await browser.close();
  if (problems.length) problems.forEach(p => fail(p));
  if (!process.exitCode) console.log('OK: editor, PDN and FEN import/export for all four variants, no console errors');
})().catch(e => {
  console.error(e);
  process.exit(1);
});
