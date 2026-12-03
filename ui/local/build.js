/*
 * Assembles the local site (task L2): dist/local-site/index.html plus the assets it needs.
 *
 * Inputs (build them first, see ui/local/build.sh):
 *  - ui/build (dev or prod): public/compiled/lidraughts.{deps,site,analyse}.js and public/css/*
 *  - cd core && sbt draughtsJS/rulesJs: public/compiled/draughts-rules.min.js
 *
 * The page must open from disk (file://): only <script>/<link> tags with relative URLs, no
 * fetch, no absolute /assets/... paths. The English i18n strings are generated from
 * translation/source/*.xml, for exactly the keys app/views/board/userAnalysisI18n.scala sends.
 *
 * Usage: node ui/local/build.js [outDir]   (default dist/local-site)
 */
const fs = require('fs');
const path = require('path');

const root = path.resolve(__dirname, '../..');
const pub = path.join(root, 'public');
const outDir = path.resolve(root, process.argv[2] || 'dist/local-site');
const assets = path.join(outDir, 'assets');
const themes = ['light', 'dark', 'transp'];

function fail(msg) {
  console.error('ui/local/build.js: ' + msg);
  process.exit(1);
}

function exists(p) {
  return fs.existsSync(p);
}

function copy(from, to) {
  fs.mkdirSync(path.dirname(to), { recursive: true });
  fs.copyFileSync(from, to);
}

function copyDir(from, to) {
  for (const e of fs.readdirSync(from, { withFileTypes: true })) {
    const f = path.join(from, e.name), t = path.join(to, e.name);
    if (e.isDirectory()) copyDir(f, t);
    else copy(f, t);
  }
}

// ----- which ui/build target is there -----

const prod = exists(path.join(pub, 'compiled/lidraughts.site.min.js')) &&
  exists(path.join(pub, 'compiled/lidraughts.analyse.min.js')) &&
  exists(path.join(pub, 'css/site.light.min.css'));
const cssMode = prod ? 'min' : 'dev';
const scripts = prod ?
  ['lidraughts.site.min.js', 'draughts-rules.min.js', 'lidraughts.analyse.min.js'] :
  ['lidraughts.deps.js', 'lidraughts.site.js', 'draughts-rules.min.js', 'lidraughts.analyse.js'];
for (const s of scripts)
  if (!exists(path.join(pub, 'compiled', s)))
    fail(`missing public/compiled/${s}: run ./ui/build and (cd core && sbt draughtsJS/rulesJs) first`);

// css the page loads up front, plus the ones ui/analyse loads on demand (lidraughts.loadCssPath)
const cssKeys = ['site', 'analyse.free', 'analyse.keyboard', 'nag-circle'];

fs.rmSync ? fs.rmSync(outDir, { recursive: true, force: true }) : fs.rmdirSync(outDir, { recursive: true });
fs.mkdirSync(assets, { recursive: true });

// ----- scripts -----

for (const s of scripts) copy(path.join(pub, 'compiled', s), path.join(assets, 'compiled', s));
copy(path.join(__dirname, 'src/local.js'), path.join(assets, 'local/local.js'));
copy(path.join(__dirname, 'src/play.js'), path.join(assets, 'local/play.js'));

// ----- css and every local file it points at -----

const referenced = new Set();
for (const key of cssKeys) for (const theme of themes) {
  const name = `${key}.${theme}.${cssMode}.css`, file = path.join(pub, 'css', name);
  if (!exists(file)) {
    if (key === 'site' || key === 'analyse.free') fail(`missing public/css/${name}: run ./ui/build first`);
    continue;
  }
  const css = fs.readFileSync(file, 'utf8');
  if (/url\(\s*['"]?\/assets\//.test(css)) fail(`${name} uses an absolute /assets/ URL`);
  const re = /url\(\s*['"]?(\.\.\/[^'")?#]+)/g;
  let m;
  while ((m = re.exec(css))) referenced.add(path.normalize(path.join('css', m[1])));
  copy(file, path.join(assets, 'css', name));
}
let missing = 0;
for (const rel of referenced) {
  const from = path.join(pub, rel);
  if (exists(from)) copy(from, path.join(assets, rel));
  else missing++;
}
if (missing) console.log(`note: ${missing} url() targets in the css are not in public/ (same as on the server)`);

copyDir(path.join(pub, 'piece-css'), path.join(assets, 'piece-css'));
copyDir(path.join(pub, 'font'), path.join(assets, 'font'));
copyDir(path.join(pub, 'sound/standard'), path.join(assets, 'sound/standard'));
copy(path.join(pub, 'favicon.64.png'), path.join(assets, 'favicon.64.png'));

// ----- i18n from translation/source, for the keys of userAnalysisI18n.scala -----

function unescapeXml(s) {
  return s.replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"')
    .replace(/&apos;/g, "'").replace(/&amp;/g, '&');
}

const xmlCache = {};
function messages(db) {
  if (xmlCache[db]) return xmlCache[db];
  const file = path.join(root, 'translation/source', db + '.xml');
  if (!exists(file)) fail(`missing translation/source/${db}.xml`);
  const xml = fs.readFileSync(file, 'utf8'), out = {};
  const str = /<string name="([^"]+)"[^>]*>([\s\S]*?)<\/string>/g;
  const plural = /<plurals name="([^"]+)"[^>]*>([\s\S]*?)<\/plurals>/g;
  const item = /<item quantity="([a-z]+)">([\s\S]*?)<\/item>/g;
  let m, i;
  while ((m = str.exec(xml))) out[m[1]] = unescapeXml(m[2]);
  while ((m = plural.exec(xml))) {
    // JsDump: the "other" form under the bare key, the rest as key:quantity
    while ((i = item.exec(m[2]))) out[i[1] === 'other' ? m[1] : `${m[1]}:${i[1]}`] = unescapeXml(i[2]);
  }
  return (xmlCache[db] = out);
}

const i18nSource = fs.readFileSync(path.join(root, 'app/views/board/userAnalysisI18n.scala'), 'utf8')
  .replace(/\/\/.*$/gm, '');
const i18n = {};
const keyRe = /\btrans\.(?:(\w+)\.)?(\w+)\b/g;
let km, unknown = [];
while ((km = keyRe.exec(i18nSource))) {
  const db = km[1] || 'site', key = km[2], msgs = messages(db);
  let found = false;
  for (const k of Object.keys(msgs))
    if (k === key || k.indexOf(key + ':') === 0) {
      i18n[k] = msgs[k];
      found = true;
    }
  if (!found) unknown.push(`${db}.${key}`);
}
if (unknown.length) fail('translation keys not found: ' + unknown.join(', '));

const enTimeago = fs.readFileSync(path.join(root, 'modules/i18n/src/main/TimeagoLocales.scala'), 'utf8')
  .match(/"en" -> """([\s\S]*?)"""/);
fs.writeFileSync(path.join(assets, 'local/i18n.js'),
  '// Generated by ui/local/build.js from translation/source (English)\n' +
  'window.lidraughtsLocal = { i18n: ' + JSON.stringify(i18n, null, 1) + ' };\n' +
  // layout.scala: lidraughts.quantity (JsQuantity, English) and the timeago locale
  "lidraughts.quantity = function(c) { return c == 1 ? 'one' : 'other'; };\n" +
  (enTimeago ? enTimeago[1] + '\n' : ''));

// ----- rún (analysis engine): engine/run-engine.js and the data scripts it loads on demand -----
// Built by engine/run/wasm/build.sh into public/vendor/run. Plain <script> loading, so it works from file://.

const runDir = path.join(pub, 'vendor/run');
const hasRun = exists(path.join(runDir, 'run-engine.js'));
if (hasRun) copyDir(runDir, path.join(outDir, 'engine'));
else console.log('note: public/vendor/run is missing, the page is built without the analysis engine');

// ----- index.html -----

const tags = scripts.map(s => `assets/compiled/${s}`)
  .concat(hasRun ? ['engine/run-engine.js'] : [])
  .concat(['assets/local/i18n.js', 'assets/local/play.js', 'assets/local/local.js'])
  .map(src => `<script src="${src}"></script>`).join('\n');
const html = fs.readFileSync(path.join(__dirname, 'index.html'), 'utf8')
  .replace(/{{theme}}/g, 'light')
  .replace(/{{cssMode}}/g, cssMode)
  .replace('{{devAttr}}', prod ? '' : 'data-dev="true" ')
  .replace('{{scripts}}', tags);
if (/(src|href)="\//.test(html)) fail('index.html has an absolute URL');
fs.writeFileSync(path.join(outDir, 'index.html'), html);

console.log(`local site (${cssMode} build, ${Object.keys(i18n).length} strings) -> ${path.relative(root, outDir)}/index.html`);
