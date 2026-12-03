// Replays every request recorded by AnalysisParityTest (JVM, real server classes) against the
// Scala.js build and checks that the answers are identical.
//
//   node parity.js <path/to/main.js> <path/to/parity-cases.json>
const assert = require('assert');
const fs = require('fs');
const path = require('path');

const [jsFile, casesFile] = process.argv.slice(2).map(f => path.resolve(f));
// The build is a plain browser script that defines the global (window.)DraughtsRules.
require('vm').runInThisContext(fs.readFileSync(jsFile, 'utf8'), { filename: jsFile });
const DraughtsRules = globalThis.DraughtsRules;
const cases = JSON.parse(fs.readFileSync(casesFile, 'utf8'));

let failures = 0;
const counts = {};
const start = Date.now();
for (const c of cases) {
  const actual = c.kind === 'anaDests' ? DraughtsRules.anaDests(c.req) : DraughtsRules.anaMove(c.req);
  const key = `${c.kind}:${c.expected.t}`;
  counts[key] = (counts[key] || 0) + 1;
  try {
    assert.deepStrictEqual(actual, c.expected);
  } catch (e) {
    if (failures++ < 5) console.error(`MISMATCH ${c.kind} ${JSON.stringify(c.req)}\n expected ${JSON.stringify(c.expected)}\n actual   ${JSON.stringify(actual)}`);
  }
}
const ms = Date.now() - start;
console.log(`${cases.length} cases, ${failures} mismatches, ${ms} ms (${(ms / cases.length).toFixed(2)} ms per call)`);
console.log(counts);

// The two positions named in the task: Frisian start position and a capture position.
const startFen = DraughtsRules.initialFen('frisian');
const startDests = DraughtsRules.anaDests({ variant: 'frisian', fen: startFen, path: '' });
assert.strictEqual(startDests.t, 'dests');
const capture = cases.find(c => c.kind === 'anaMove' && c.req.variant === 'frisian' && c.expected.t === 'node' && c.req.fullCapture && c.expected.d.node.uci.length > 6);
assert.ok(capture, 'a Frisian multi-capture case exists');
assert.deepStrictEqual(DraughtsRules.anaMove(capture.req), capture.expected);
console.log('Frisian start dests:', startDests.d.dests);
console.log('Frisian capture example:', JSON.stringify(capture.req), '->', capture.expected.d.node.san);

process.exit(failures ? 1 : 0);
