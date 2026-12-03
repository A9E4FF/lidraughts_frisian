// lidraughts_frisian: packs the Emscripten worker and the engine data into plain scripts (engine/run/wasm/build.sh).
//   node pack.js <run-worker.js> <engine/run/data> <loader.js> <out dir>
// Data files are base64 in a string literal (gzip first when that saves more than 15 %), so that a page opened
// from disk can load them with a <script> tag.
'use strict';
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const crypto = require('crypto');

const [workerFile, dataDir, loaderFile, outDir] = process.argv.slice(2);

const variantFiles = { frisian8: ['eval_frisian8.net'], frisian10: ['eval_frisian10.net'], frisian12: ['eval_frisian12.net'], maleys10: [] };
const bookFiles = { frisian10: ['book_frisian10'] };

const dataScripts = {};
const all = new Set([].concat(...Object.values(variantFiles), ...Object.values(bookFiles)));
for (const file of [...all].sort()) {
  const raw = fs.readFileSync(path.join(dataDir, file));
  const gz = zlib.gzipSync(raw, { level: 9, mtime: 0 });
  const useGz = gz.length < raw.length * 0.85;
  const script = 'run-data-' + file.replace(/\.net$/, '').replace(/[^a-z0-9_]/gi, '_') + '.js';
  const b64 = (useGz ? gz : raw).toString('base64');
  fs.writeFileSync(path.join(outDir, script),
    '/* rún engine data ' + file + ' (' + raw.length + ' bytes' + (useGz ? ', gzip' : '') + '), GPL-3.0; see engine/run/wasm */\n' +
    '(window.RunEngineData = window.RunEngineData || {})[' + JSON.stringify(file) + '] = {enc: ' +
    JSON.stringify(useGz ? 'gzip' : 'raw') + ', b64: "' + b64 + '"};\n');
  dataScripts[file] = { script, size: raw.length };
}

const worker = fs.readFileSync(workerFile, 'utf8');
const version = crypto.createHash('sha256').update(worker).digest('hex').slice(0, 8);
let loader = fs.readFileSync(loaderFile, 'utf8');
const subst = {
  "'/*RUN_VERSION*/'": JSON.stringify(version),
  "/*WORKER_SOURCE*/''": JSON.stringify(worker),
  '/*VARIANT_FILES*/{}': JSON.stringify(variantFiles),
  '/*BOOK_FILES*/{}': JSON.stringify(bookFiles),
  '/*DATA_SCRIPTS*/{}': JSON.stringify(dataScripts),
};
for (const [k, v] of Object.entries(subst)) {
  if (!loader.includes(k)) throw new Error('placeholder missing in loader: ' + k);
  loader = loader.replace(k, () => v); // a function, so that "$" in v is taken literally
}
fs.writeFileSync(path.join(outDir, 'run-engine.js'), loader);
