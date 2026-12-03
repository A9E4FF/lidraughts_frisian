// Rules parity harness (task R7): the site's rules (window.DraughtsRules, Scala.js build of modules/draughts)
// against rún's own rules (engine/run/tools/parity, the engine's generator and Pos::succ).
//
// Random games are played with the site's legal moves, so the engine has to follow the same moves. At every
// ply the harness compares: the complete legal moves (as "from>to(captured)" field numbers), whose turn it is,
// whether the game ends, the winner at the end, the Frisian 2- and 7-move king draws, and the king-move counters
// (the Frisian three-move rule, read from the site's FEN and from the engine). Repetition is not a draw in Frisian.
//
//   node rules-parity.js <draughts-rules.min.js> <engine/run/tools/parity> [games=20] [seed=1] [plies=400]
//
// Exit status 1 on any mismatch. Prints what was compared.
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const [rulesFile, parityBin, gamesArg, seedArg, pliesArg] = process.argv.slice(2);
if (!rulesFile || !parityBin) {
  console.error('usage: node rules-parity.js <draughts-rules.min.js> <tools/parity> [games] [seed] [plies]');
  process.exit(2);
}
require('vm').runInThisContext(fs.readFileSync(path.resolve(rulesFile), 'utf8'), { filename: rulesFile });
const R = globalThis.DraughtsRules;

const VARIANTS = { frisian8: 'frisian8', frisian: 'frisian10', frisian12: 'frisian12', maleys: 'maleys10' };
const games = parseInt(gamesArg || '20', 10);
const seed0 = parseInt(seedArg || '1', 10);
const maxPlies = parseInt(pliesArg || '400', 10);

// small seeded PRNG (mulberry32) so a failing game can be replayed from its seed
function rng(seed) {
  let a = seed >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

const canon = m => `${m.orig}>${m.dest}` + (m.taken.length ? `(${m.taken.join(',')})` : '');

// The king-move counters the site writes at the end of its FEN: "+<black count><square>+<white count><square>".
// A counter only restricts a king standing on its square while its side still has men (the engine clears it
// otherwise). The site keeps a stale counter after that king is captured; it cannot change any move, so the
// comparison uses the effective counter and counts the stale ones.
function siteKings(fen) {
  const m0 = /\+(\d)(\d*)\+(\d)(\d*)$/.exec(fen);
  // squares may be zero-padded ("06"), the engine writes "6"
  const m = m0 && [m0[0], m0[1], m0[2] && String(parseInt(m0[2], 10)), m0[3], m0[4] && String(parseInt(m0[4], 10))];
  const parts = fen.split(':');
  const pieces = (side) => { // side: 1 = white, 2 = black (FEN parts 1 and 2)
    const toks = (parts[side] || '').slice(1).split(',').filter(Boolean);
    return { kings: new Set(toks.filter(t => t[0] === 'K').map(t => t.slice(1))), men: toks.some(t => t[0] !== 'K') };
  };
  const white = pieces(1), black = pieces(2);
  const effective = (count, sq, own) => (count !== '0' && own.kings.has(sq) && own.men) ? `${count},${sq}` : '0,-';
  if (!m) return { white: '0,-', black: '0,-', stale: false };
  const w = effective(m[3], m[4], white), b = effective(m[1], m[2], black);
  const stale = (m[3] !== '0' && w === '0,-') || (m[1] !== '0' && b === '0,-');
  return { white: w, black: b, stale };
}

const report = { variants: {}, mismatches: [] };
const seen = (v) => (report.variants[v] = report.variants[v] || { games: 0, plies: 0, moves: 0, ends: {}, autoDraws: 0, kingPlies: 0 });

// phase 1: the site plays every game, recording what it reports at every ply
const scripts = {}; // per variant: { commands, expect: [{moves, state, play}] }
for (const [key, engineVariant] of Object.entries(VARIANTS)) {
  const v = key;
  const rand = rng(seed0 * 1000 + Object.keys(VARIANTS).indexOf(key));
  const expect = [];
  const commands = [];
  for (let g = 0; g < games; g++) {
    let fen = R.initialFen(v);
    commands.push('start');
    seen(v).games++;
    const gameExpect = [];
    const hist = [];
    for (let ply = 0; ply < maxPlies; ply++) {
      const sit = R.situation(v, fen);
      const kings = siteKings(fen);
      const moves = [...new Set(sit.moves.map(canon))].sort(); // a capture path can repeat its captured set
      const siteEnd = sit.moves.length === 0;
      const e = { ply, moves, turn: sit.turn, end: siteEnd, winner: sit.winner || 'none', autoDraw: sit.autoDraw, kings, fen };
      gameExpect.push(e);
      commands.push('moves', 'state');
      seen(v).plies++;
      seen(v).moves += moves.length;
      if (kings.black !== '0,-' || kings.white !== '0,-') seen(v).kingPlies++;
      if (kings.stale) seen(v).stalePlies = (seen(v).stalePlies || 0) + 1;
      if (siteEnd || sit.autoDraw) {
        if (sit.autoDraw) seen(v).autoDraws++;
        break;
      }
      const pick = sit.moves[Math.floor(rand() * sit.moves.length)];
      const reply = R.move(v, fen, String(pick.orig), String(pick.dest), '', pick.uci, true);
      if (!reply || reply.error || !reply.node) {
        report.mismatches.push({ variant: v, game: g, ply, what: 'site refused its own legal move', move: pick.uci, reply });
        break;
      }
      e.played = canon(pick);
      hist.push(e.played);
      e.history = hist.slice(-8);
      e.trail = gameExpect.slice(-5).map(x => x.fen);
      commands.push(`play ${canon(pick)}`);
      fen = reply.node.fen;
    }
    expect.push(gameExpect);
    const last = gameExpect[gameExpect.length - 1];
    const ends = seen(v).ends;
    const kind = last.autoDraw ? 'autoDraw' : last.end ? (last.winner === 'none' ? 'end-no-winner' : 'end') : 'cut-off';
    ends[kind] = (ends[kind] || 0) + 1;
  }
  scripts[v] = { engineVariant, commands, expect };
}

// phase 2: replay the same moves in rún's rules and compare
for (const [v, { engineVariant, commands, expect }] of Object.entries(scripts)) {
  const out = spawnSync(path.resolve(parityBin), [engineVariant], { input: commands.join('\n') + '\nquit\n', encoding: 'utf8', maxBuffer: 1 << 30 });
  if (out.status !== 0) {
    report.mismatches.push({ variant: v, what: 'parity tool failed', stderr: out.stderr });
    continue;
  }
  const lines = out.stdout.split('\n');
  let li = 0;
  const next = () => lines[li++];
  let stop = false;
  for (let g = 0; g < expect.length && !stop; g++) {
    if (next() !== 'ok') { report.mismatches.push({ variant: v, game: g, what: 'start not ok' }); break; }
    for (const e of expect[g]) {
      const before = report.mismatches.length;
      const engMoves = next().split(';').filter(s => s.length);
      const st = next(); // turn=.. end=.. winner=.. kw=.. kb=.. men_w=.. men_b=..
      const f = Object.fromEntries(st.split(' ').map(kv => kv.split('=')));
      const ctx = { variant: v, game: g, ply: e.ply };
      if (JSON.stringify(engMoves) !== JSON.stringify(e.moves)) {
        report.mismatches.push({ ...ctx, what: 'legal moves', site: e.moves, engine: engMoves, fen: e.fen });
        break;
      }
      seen(v).movesCompared = (seen(v).movesCompared || 0) + e.moves.length;
      if (f.turn !== e.turn) { report.mismatches.push({ ...ctx, what: 'side to move', site: e.turn, engine: f.turn }); break; }
      const engEnd = f.end === '1';
      if (engEnd !== e.end) { report.mismatches.push({ ...ctx, what: 'game end', site: e.end, engine: engEnd, fen: e.fen }); break; }
      // the Frisian 2- and 7-move king draws: the site (autoDraw) and rún (Node::is_king_draw) must agree at every ply
      const engDraw = f.draw === '1';
      if (engDraw !== e.autoDraw) { report.mismatches.push({ ...ctx, what: 'king draw', site: e.autoDraw, engine: engDraw, history: e.history, fen: e.fen }); break; }
      if (e.end && f.winner !== e.winner) { report.mismatches.push({ ...ctx, what: 'winner', site: e.winner, engine: f.winner, fen: e.fen }); break; }
      if (f.kw !== e.kings.white || f.kb !== e.kings.black) {
        report.mismatches.push({ ...ctx, what: 'king-move counter', history: e.history, trail: e.trail, site: { white: e.kings.white, black: e.kings.black }, engine: { white: f.kw, black: f.kb }, fen: e.fen });
        break;
      }
      if (e.played) { if (next() !== 'ok') { report.mismatches.push({ ...ctx, what: 'engine refused the site move', move: e.played }); break; } }
    }
    if (report.mismatches.length) stop = true; // the reader is out of step after a mismatch: stop this variant
  }
}

// a site-only draw rule (autoDraw: the 2- and 7-move endings) is reported, not hidden
for (const v of Object.keys(report.variants)) {
  const s = report.variants[v];
  console.log(`${v.padEnd(9)} games=${s.games} plies=${s.plies} legal-moves=${s.moves} king-plies=${s.kingPlies} ends=${JSON.stringify(s.ends)} site-autoDraw=${s.autoDraws} stale-counter-plies=${s.stalePlies || 0}`);
}
const shown = report.mismatches.slice(0, 10);
for (const m of shown) console.log('MISMATCH', JSON.stringify(m));
console.log(`${report.mismatches.length} mismatches`);
process.exit(report.mismatches.length ? 1 : 0);
