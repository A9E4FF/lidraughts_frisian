/*
 * Assembles the local site (tasks L2, L3): dist/local-site/index.html (analysis board) and
 * dist/local-site/editor.html (board editor), plus the assets they need.
 *
 * Inputs (build them first, see ui/local/build.sh):
 *  - ui/build (dev or prod): public/compiled/lidraughts.{deps,site,analyse,editor}.js and public/css/*
 *  - cd core && sbt draughtsJS/rulesJs: public/compiled/draughts-rules.min.js
 *
 * The pages must open from disk (file://): only <script>/<link> tags with relative URLs, no
 * fetch, no absolute /assets/... paths. The English i18n strings are generated from
 * translation/source/*.xml, for exactly the keys that app/views/board/userAnalysisI18n.scala,
 * app/views/analyse/jsI18n.scala (the game page: "Learn from your mistakes") and
 * app/views/board/bits.scala (the editor) send. The local pages' own English text is LOCAL_TEXT
 * below; every t('key') in ui/local/src must have an entry there, or the build fails.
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

// English text of the local pages (ui/local/src), by key. Placeholders in {braces}.
const LOCAL_TEXT = {
  openPdnFile: 'Open PDN file',
  downloadPdn: 'Download PDN',
  pdnNotRead: 'Could not read this PDN: {error}',
  pdnUnsupported: 'This site does not offer the variant {variant}. Showing the start position instead.',
  pdnIllegalMove: 'Stopped at the move {move}: {error}',
  pdnStopped: 'Stopped reading the PDN: {error}',
  fenInvalid: 'Not a valid {variant} position: {fen}. Showing the start position instead.',
  // play page (ui/local/src/play.js) and the links to it
  playAgainstRun: 'Play against rún',
  you: 'You',
  illegalMove: 'That is not a legal move: {error}',
  yourMove: 'Your move.',
  gameOver: 'Game over.',
  thinking: 'rún is thinking (depth {depth}).',
  thinkingDepth: 'rún is thinking: depth {depth} of {max}.',
  engineFailed: 'rún could not play its move.',
  variant: 'Variant',
  colour: 'Colour',
  white: 'White',
  black: 'Black',
  random: 'Random',
  strength: 'Strength',
  timePerMove: 'Time per move',
  depth: 'Depth {depth}',
  secondOne: '1 second',
  seconds: '{n} seconds',
  newGame: 'New game',
  play: 'Play',
  useBook: "Use the engine's opening book",
  randomBook: 'Play from a random book position',
  analysisBoard: 'Analysis board',
  localGame: 'Local game'
};

// English strings the server's translations do not give the way the local site needs them: the engine's
// name is rún, and the round page's "level" line names it so (translation: "%1$s level %2$s")
const I18N_OVERRIDE = {
  aiNameLevelAiLevel: 'rún level %2$s'
};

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
const bundle = name => prod ? name.replace(/\.js$/, '.min.js') : name;
// the scripts each page loads, in order (the same bundles as the server pages)
const pages = [{
  name: 'index.html',
  template: 'index.html',
  bundles: [bundle('lidraughts.deps.js'), bundle('lidraughts.site.js'), 'draughts-rules.min.js', bundle('lidraughts.analyse.js')],
  local: ['common.js', 'start.js', 'links.js', 'analysis.js', 'local.js'],
  engine: true
}, {
  name: 'editor.html',
  template: 'editor.html',
  bundles: [bundle('lidraughts.deps.js'), bundle('lidraughts.site.js'), 'draughts-rules.min.js', bundle('lidraughts.editor.js')],
  local: ['common.js', 'start.js', 'links.js', 'editor.js']
}, {
  // the round page (ui/round) with rún as the opponent: app/views/round/player.scala, without a server
  name: 'play.html',
  template: 'play.html',
  bundles: [bundle('lidraughts.deps.js'), bundle('lidraughts.site.js'), 'draughts-rules.min.js', bundle('lidraughts.round.js')],
  local: ['common.js', 'start.js', 'play.js'],
  engine: true
}, {
  // the pattern list of the 10 x 10 evaluation (ui/local/src/patterns.js): the engine's patterns, no site bundles
  name: 'patterns.html',
  template: 'patterns.html',
  bundles: [],
  local: ['patterns.js'],
  engine: true
}];
// the production bundles have no deps file: site.min contains them
for (const page of pages) {
  if (prod) page.bundles = page.bundles.filter(s => s !== 'lidraughts.deps.min.js');
  for (const s of page.bundles)
    if (!exists(path.join(pub, 'compiled', s)))
      fail(`missing public/compiled/${s}: run ./ui/build and (cd core && sbt draughtsJS/rulesJs) first`);
}

// css the pages load up front, plus the ones ui/analyse loads on demand (lidraughts.loadCssPath)
const cssKeys = ['site', 'lobby', 'analyse.local', 'analyse.keyboard', 'nag-circle', 'editor', 'round'];

fs.rmSync ? fs.rmSync(outDir, { recursive: true, force: true }) : fs.rmdirSync(outDir, { recursive: true });
fs.mkdirSync(assets, { recursive: true });

// ----- scripts -----

const allBundles = new Set(pages.flatMap(p => p.bundles));
for (const s of allBundles) copy(path.join(pub, 'compiled', s), path.join(assets, 'compiled', s));
const localSrc = fs.readdirSync(path.join(__dirname, 'src')).filter(f => f.endsWith('.js'));
for (const f of localSrc) copy(path.join(__dirname, 'src', f), path.join(assets, 'local', f));
// lidraughts' own advantage chart for the computer analysis (ui/analyse serverSideUnderboard -> chart/acpl.js),
// with the Highcharts it draws on: the chart loader reads these from assets/javascripts and assets/vendor
copyDir(path.join(pub, 'javascripts/chart'), path.join(assets, 'javascripts/chart'));
copy(path.join(pub, 'vendor/highcharts-4.2.5/highcharts.js'), path.join(assets, 'vendor/highcharts-4.2.5/highcharts.js'));

// every t('key') of the local pages needs its English text
const used = new Set();
for (const f of localSrc) {
  const re = /\bt\('(\w+)'/g;
  const src = fs.readFileSync(path.join(__dirname, 'src', f), 'utf8');
  let m;
  while ((m = re.exec(src))) used.add(m[1]);
}
const missingText = [...used].filter(k => !(k in LOCAL_TEXT));
if (missingText.length) fail('no English text in LOCAL_TEXT for: ' + missingText.join(', '));

// ----- css and every local file it points at -----

const referenced = new Set();
for (const key of cssKeys) for (const theme of themes) {
  const name = `${key}.${theme}.${cssMode}.css`, file = path.join(pub, 'css', name);
  if (!exists(file)) {
    if (key === 'site' || key === 'lobby' || key === 'analyse.local' || key === 'editor' || key === 'round') fail(`missing public/css/${name}: run ./ui/build first`);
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

// ----- i18n from translation/source, for the keys the pages use -----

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

const i18n = {};
for (const scala of ['app/views/board/userAnalysisI18n.scala', 'app/views/board/bits.scala', 'app/views/analyse/jsI18n.scala', 'app/views/round/jsI18n.scala']) {
  const i18nSource = fs.readFileSync(path.join(root, scala), 'utf8').replace(/\/\/.*$/gm, '');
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
  if (unknown.length) fail(`translation keys not found in ${scala}: ` + unknown.join(', '));
}

Object.assign(i18n, I18N_OVERRIDE);

const enTimeago = fs.readFileSync(path.join(root, 'modules/i18n/src/main/TimeagoLocales.scala'), 'utf8')
  .match(/"en" -> """([\s\S]*?)"""/);
fs.writeFileSync(path.join(assets, 'local/i18n.js'),
  '// Generated by ui/local/build.js from translation/source (English) and LOCAL_TEXT\n' +
  'window.lidraughtsLocal = { i18n: ' + JSON.stringify(i18n, null, 1) + ', text: ' + JSON.stringify(LOCAL_TEXT, null, 1) + ' };\n' +
  // layout.scala: lidraughts.quantity (JsQuantity, English) and the timeago locale
  "lidraughts.quantity = function(c) { return c == 1 ? 'one' : 'other'; };\n" +
  (enTimeago ? enTimeago[1] + '\n' : ''));

// ----- rún (analysis engine): engine/run-engine.js and the data scripts it loads on demand -----
// Built by engine/run/wasm/build.sh into public/vendor/run. Plain <script> loading, so it works from file://.
// Only the analysis page needs it.

const runDir = path.join(pub, 'vendor/run');
const hasRun = exists(path.join(runDir, 'run-engine.js'));
if (hasRun) copyDir(runDir, path.join(outDir, 'engine'));
else console.log('note: public/vendor/run is missing, the pages are built without the analysis engine');

// ----- pages -----

for (const page of pages) {
  const tags = page.bundles.map(s => `assets/compiled/${s}`)
    .concat(page.engine && hasRun ? ['engine/run-engine.js'] : [])
    .concat(['assets/local/i18n.js'])
    .concat(page.local.map(s => `assets/local/${s}`))
    .map(src => `<script src="${src}"></script>`).join('\n');
  const html = fs.readFileSync(path.join(__dirname, page.template), 'utf8')
    .replace(/{{theme}}/g, 'light')
    .replace(/{{cssMode}}/g, cssMode)
    .replace('{{devAttr}}', prod ? '' : 'data-dev="true" ')
    .replace('{{scripts}}', tags);
  if (/(src|href)="\//.test(html)) fail(`${page.name} has an absolute URL`);
  fs.writeFileSync(path.join(outDir, page.name), html);
}

// the homepage has no scripts of its own: lidraughts' site and lobby CSS, and links to the other pages
fs.writeFileSync(path.join(outDir, 'home.html'), fs.readFileSync(path.join(__dirname, 'home.html'), 'utf8')
  .replace(/{{theme}}/g, 'light')
  .replace(/{{cssMode}}/g, cssMode));
// the local server: start-server.sh / run-local-site.bat run serve.js from the site folder (Node only, no build)
for (const f of ['serve.js', 'start-server.sh', 'run-local-site.bat']) copy(path.join(__dirname, f), path.join(outDir, f));

console.log(`local site (${cssMode} build, ${Object.keys(i18n).length} strings, ${pages.length + 1} pages) -> ${path.relative(root, outDir)}`);
