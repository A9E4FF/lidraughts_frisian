/* rún in the browser (lidraughts_frisian, engine/run/wasm). GPL-3.0, see engine/run/LICENSE.
 *
 * Load this file with a <script> tag (it works from file:// as well as over http), then:
 *
 *   var w = RunEngine.createWorker();          // a drop-in for `new Worker(url)` of lidraughts' Scan builds
 *   w.addEventListener('message', function (e) { console.log(e.data); });   // or w.onmessage = ...
 *   w.postMessage('hub');
 *   w.postMessage('set-param name=variant value=frisian12');   // frisian8 | frisian10 | frisian12 | maleys10
 *   w.postMessage('init');
 *   w.postMessage('pos start'); w.postMessage('level depth=12'); w.postMessage('go analyze');
 *   w.postMessage('stop');                     // aborts a running search, as on the native engine
 *   w.terminate();
 *
 * One engine (all four variants, ~0.7 MB) runs in a Web Worker started from a Blob URL, because browsers refuse
 * `new Worker(fileUrl)` and `fetch` on pages opened from disk.  The data a variant needs (networks, opening book)
 * is in separate run-data-*.js scripts next to this one; they are loaded with <script> tags only when a
 * "set-param name=variant" or "set-param name=book value=true" line needs them, and handed to the worker before
 * that line, so Frisian 8x8 and Maleys download nothing more.  RunEngine.preload(variant) starts that early.
 */
(function () {
  'use strict';

  var R = window.RunEngine = window.RunEngine || {};
  if (R.createWorker) return;

  var current = document.currentScript;
  var base = current && current.src ? current.src.replace(/[^\/]*$/, '') : '';

  R.version = '/*RUN_VERSION*/';
  R.base = base;
  R.workerSource = /*WORKER_SOURCE*/'';

  // site variant key -> rún variant (engine/run/VENDORED.md)
  R.siteVariants = { frisian8: 'frisian8', frisian: 'frisian10', frisian12: 'frisian12', maleys: 'maleys10' };

  // rún variant -> data files it needs (data/<name> in the engine's file system)
  R.variantFiles = /*VARIANT_FILES*/{};
  R.bookFiles = /*BOOK_FILES*/{};
  // data file -> script that defines it, and its size in bytes
  R.dataScripts = /*DATA_SCRIPTS*/{};

  var data = window.RunEngineData = window.RunEngineData || {}; // filled by run-data-*.js: name -> {enc, b64}
  var scripts = {};  // script name -> Promise
  var decoded = {};  // data file -> Promise<Uint8Array>
  var blobUrl = null;

  function loadScript(name) {
    if (!scripts[name]) {
      scripts[name] = new Promise(function (resolve, reject) {
        var s = document.createElement('script');
        s.src = R.base + name;
        s.async = true;
        s.onload = function () { resolve(); };
        s.onerror = function () { delete scripts[name]; reject(new Error('rún: cannot load ' + s.src)); };
        document.head.appendChild(s);
      });
    }
    return scripts[name];
  }

  function base64(b64) {
    var bin = atob(b64), n = bin.length, out = new Uint8Array(n);
    for (var i = 0; i < n; i++) out[i] = bin.charCodeAt(i);
    return out;
  }

  function gunzip(bytes) {
    if (typeof DecompressionStream === 'undefined') return Promise.reject(new Error('rún: this browser cannot decompress the engine data (DecompressionStream)'));
    var stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'));
    return new Response(stream).arrayBuffer().then(function (buf) { return new Uint8Array(buf); });
  }

  // Promise<Uint8Array> with the contents of data file `file`
  function dataFile(file) {
    if (!decoded[file]) {
      var info = R.dataScripts[file];
      if (!info) return Promise.reject(new Error('rún: unknown data file ' + file));
      decoded[file] = loadScript(info.script).then(function () {
        var d = data[file];
        if (!d) throw new Error('rún: ' + info.script + ' did not define ' + file);
        delete data[file]; // keep only the decoded copy
        var bytes = base64(d.b64);
        return d.enc === 'gzip' ? gunzip(bytes) : bytes;
      });
      decoded[file].catch(function () { delete decoded[file]; });
    }
    return decoded[file];
  }

  function filesFor(line) {
    var m = /^\s*set-param\s+name=(\S+)\s+value=(\S+)/.exec(line);
    if (!m) return [];
    if (m[1] === 'variant') return R.variantFiles[m[2]] || [];
    if (m[1] === 'book' && m[2] === 'true') return Object.keys(R.bookFiles).reduce(function (a, v) { return a.concat(R.bookFiles[v]); }, []);
    return [];
  }

  // starts downloading and decoding the data of a variant (rún or site key) ahead of time
  R.preload = function (variant, book) {
    var v = R.siteVariants[variant] || variant;
    var files = (R.variantFiles[v] || []).concat(book ? (R.bookFiles[v] || []) : []);
    return Promise.all(files.map(dataFile)).then(function () {});
  };

  // bytes of data a variant needs (0 for frisian8 and maleys10)
  R.dataSize = function (variant, book) {
    var v = R.siteVariants[variant] || variant;
    var files = (R.variantFiles[v] || []).concat(book ? (R.bookFiles[v] || []) : []);
    return files.reduce(function (n, f) { return n + R.dataScripts[f].size; }, 0);
  };

  function EngineWorker() {
    if (!blobUrl) blobUrl = URL.createObjectURL(new Blob([R.workerSource], { type: 'text/javascript' }));
    var self = this;
    this.worker = new Worker(blobUrl);
    this.onmessage = null;
    this.onerror = null;
    this.sent = {};             // data files already in this worker
    this.chain = null;          // pending data loads; later lines wait for them, in order
    this.listeners = [];
    this.worker.onmessage = function (e) {
      if (self.onmessage) self.onmessage(e);
      for (var i = 0; i < self.listeners.length; i++) self.listeners[i](e);
    };
    this.worker.onerror = function (e) { self.fail(e); };
  }

  EngineWorker.prototype.fail = function (e) {
    if (this.onerror) this.onerror(e);
    else if (window.console) console.error(e && e.message ? e.message : e);
  };

  EngineWorker.prototype.post = function (line) {
    var self = this;
    var files = filesFor(line).filter(function (f) { return !self.sent[f]; });
    if (!files.length && !this.chain) return this.worker.postMessage(line);
    files.forEach(function (f) { self.sent[f] = true; });
    var loads = Promise.all(files.map(dataFile));
    var chain = (this.chain || Promise.resolve()).then(function () { return loads; }).then(function (bytes) {
      for (var i = 0; i < files.length; i++) self.worker.postMessage({ runFile: files[i], data: bytes[i] });
      self.worker.postMessage(line);
    }, function (err) {
      files.forEach(function (f) { delete self.sent[f]; });
      self.fail(err);
      self.worker.postMessage(line); // the engine answers what it can (e.g. material-only evaluation on 12x12)
    });
    this.chain = chain;
    chain.then(function () { if (self.chain === chain) self.chain = null; });
  };

  EngineWorker.prototype.postMessage = function (msg) {
    if (typeof msg === 'string') this.post(msg);
    else this.worker.postMessage(msg);
  };

  EngineWorker.prototype.addEventListener = function (type, fn) {
    if (type === 'message') this.listeners.push(fn);
    else this.worker.addEventListener(type, fn);
  };

  EngineWorker.prototype.removeEventListener = function (type, fn) {
    if (type === 'message') this.listeners = this.listeners.filter(function (l) { return l !== fn; });
    else this.worker.removeEventListener(type, fn);
  };

  EngineWorker.prototype.terminate = function () {
    this.worker.terminate();
  };

  R.createWorker = function () {
    return new EngineWorker();
  };
})();
