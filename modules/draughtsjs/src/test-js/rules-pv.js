// Principal variations (task R7): every move of every principal variation that rún prints is a legal move of the
// site's rules, in all four variants. Random positions come from random games played with the site's rules; rún
// searches each one over the Hub protocol (set-param variant, pos start moves="...", level depth, go analyze).
//
//   node rules-pv.js <draughts-rules.min.js> <engine/run/scan> [positions=6] [seed=1] [nodes=200000]
//
// The search is limited by nodes, not depth: Maleys positions can take half a minute at depth 3.
//
// A Hub move is "from-to" for a quiet move and "from x to x captured1 x captured2 ..." for a capture: the final
// square, then the captured pieces in ascending order (rún's move::to_hub). Each move must match a site move
// (validMovesFinal) of the position it is played in, by origin, destination and captured set; the line is then
// followed on the site board, so the whole PV must be legal.
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');

const [rulesFile, scanArg, posArg, seedArg, depthArg] = process.argv.slice(2);
if (!rulesFile || !scanArg) {
  console.error('usage: node rules-pv.js <draughts-rules.min.js> <engine/run/scan> [positions] [seed] [depth]');
  process.exit(2);
}
require('vm').runInThisContext(fs.readFileSync(path.resolve(rulesFile), 'utf8'), { filename: rulesFile });
const R = globalThis.DraughtsRules;
const scan = path.resolve(scanArg);
const perVariant = parseInt(posArg || '6', 10);
const seed0 = parseInt(seedArg || '1', 10);
const nodes = parseInt(depthArg || '200000', 10);
const VARIANTS = { frisian8: 'frisian8', frisian: 'frisian10', frisian12: 'frisian12', maleys: 'maleys10' };

function rng(seed) {
  let a = seed >>> 0;
  return () => { a = (a + 0x6d2b79f5) >>> 0; let t = a; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}
const pad = n => String(n).padStart(2, '0');

// one Hub session per variant: send a command, wait for its answer line
class Engine {
  constructor(variant) {
    this.variant = variant;
    this.proc = spawn(scan, ['hub'], { cwd: path.dirname(scan) });
    this.buf = ''; this.lines = []; this.waiters = [];
    this.proc.stdout.on('data', d => {
      this.buf += d.toString();
      let i;
      while ((i = this.buf.indexOf('\n')) >= 0) {
        const line = this.buf.slice(0, i).trim(); this.buf = this.buf.slice(i + 1);
        this.lines.push(line);
        this.waiters = this.waiters.filter(w => { if (w.test(line)) { w.resolve(line); return false; } return true; });
      }
    });
    this.proc.stderr.on('data', () => {});
    this.exited = new Promise(r => this.proc.on('exit', r));
    this.send(`hub\nset-param name=book value=false\nset-param name=variant value=${variant}\ninit\n`);
  }
  send(text) { this.proc.stdin.write(text); }
  // resolves with the first line matching `re` that arrives after this call, and the info lines before it
  until(re) {
    return new Promise(resolve => {
      const found = [];
      const w = { test: l => { if (/^info/.test(l)) found.push(l); return re.test(l); }, resolve: l => resolve({ line: l, infos: found }) };
      this.waiters.push(w);
    });
  }
  async search(moves, limit) {
    const pos = moves.length ? `pos start moves="${moves.join(' ')}"` : 'pos start';
    const level = `level nodes=${limit}`;
    this.send(`${pos}\n${level}\ngo analyze\n`);
    return this.until(/^done/);
  }
  // scan does not always exit on quit while its stdin stays open: close the pipe and stop it if it lingers
  close() {
    this.send('quit\n');
    this.proc.stdin.end();
    setTimeout(() => this.proc.kill(), 2000);
  }
}

// Hub string of a site move (see the notation above)
function hubMove(m) {
  if (!m.taken.length) return `${m.orig}-${m.dest}`;
  return [`${m.orig}`, `${m.dest}`, ...[...m.taken].sort((a, b) => a - b)].join('x');
}
// the site move a Hub string denotes, in a position: same origin, destination and captured set
function findSiteMove(moves, hub) {
  const nums = hub.split(/[-x]/).map(Number);
  const [orig, dest, ...caps] = nums;
  return moves.find(m => m.orig === orig && m.dest === dest &&
    m.taken.length === caps.length && [...m.taken].sort((a, b) => a - b).every((q, i) => q === caps[i]));
}

async function main() {
  const rand = rng(seed0);
  const report = { checked: 0, pvMoves: 0, mismatches: [], variants: {} };
  for (const [key, engineVariant] of Object.entries(VARIANTS)) {
    const eng = new Engine(engineVariant);
    const stats = report.variants[key] = { positions: 0, pvMoves: 0 };
    // random games: remember the Hub move list of each ply, search a few of them
    for (let g = 0; g < perVariant; g++) {
      let fen = R.initialFen(key);
      const hub = [];
      // Maleys searches from deep positions can run for minutes in rún (task G1), so Maleys is checked near the start
      const plies = key === 'maleys' ? 2 + Math.floor(rand() * 6) : 4 + Math.floor(rand() * 30);
      for (let ply = 0; ply < plies; ply++) {
        const sit = R.situation(key, fen);
        if (!sit.moves.length || sit.autoDraw) break;
        const pick = sit.moves[Math.floor(rand() * sit.moves.length)];
        const reply = R.move(key, fen, String(pick.orig), String(pick.dest), '', pick.uci, true);
        if (reply.error) throw new Error(`site refused its own move ${pick.uci} in ${fen}`);
        hub.push(hubMove(pick));
        fen = reply.node.fen;
      }
      // search the position reached by these moves in rún, then play the PV on the site board
      const sit0 = R.situation(key, fen);
      if (!sit0.moves.length) continue;
      if (process.env.PV_DEBUG) console.error(key, g, hub.length, JSON.stringify(hub));
      const res = await eng.search(hub, nodes);
      stats.positions++;
      const pvLine = [...res.infos].reverse().map(l => /pv="([^"]*)"|pv=(\S+)/.exec(l)).find(Boolean);
      if (!pvLine) { report.mismatches.push({ variant: key, what: 'no pv in the search output', line: res.line }); continue; }
      const pv = (pvLine[1] ?? pvLine[2]).trim().split(/\s+/).filter(Boolean);
      let cur = fen;
      for (let i = 0; i < pv.length; i++) {
        const sit = R.situation(key, cur);
        const m = findSiteMove(sit.moves, pv[i]);
        if (!m) {
          report.mismatches.push({ variant: key, what: 'PV move not legal on the site', ply: hub.length + i, move: pv[i], fen: cur, pv: pv.join(' ') });
          break;
        }
        stats.pvMoves++;
        const r = R.move(key, cur, String(m.orig), String(m.dest), '', m.uci, true);
        if (r.error) { report.mismatches.push({ variant: key, what: 'site refused a PV move', move: pv[i], fen: cur }); break; }
        cur = r.node.fen;
      }
    }
    eng.close();
    await eng.exited;
  }
  for (const [k, s] of Object.entries(report.variants)) console.log(`${k.padEnd(9)} positions=${s.positions} pv-moves-checked=${s.pvMoves}`);
  for (const m of report.mismatches.slice(0, 10)) console.log('MISMATCH', JSON.stringify(m));
  console.log(`${report.mismatches.length} mismatches`);
  process.exit(report.mismatches.length ? 1 : 0);
}
main().catch(e => { console.error(e); process.exit(2); });
