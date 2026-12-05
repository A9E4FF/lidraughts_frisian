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
 * that line, so Maleys downloads nothing more.  RunEngine.preload(variant) starts that early.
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
  // rún variant -> data for the "probe" command (endgame databases), loaded before the first probe
  R.probeFiles = /*PROBE_FILES*/{};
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

  function filesFor(line, variant) {
    if (/^\s*probe\b/.test(line)) return R.probeFiles[variant] || [];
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

  // bytes of data a variant needs (0 for maleys10)
  R.dataSize = function (variant, book) {
    var v = R.siteVariants[variant] || variant;
    var files = (R.variantFiles[v] || []).concat(book ? (R.bookFiles[v] || []) : []);
    return files.reduce(function (n, f) { return n + R.dataScripts[f].size; }, 0);
  };

  // ---- endgame databases (Frisian 8x8, 2-4 pieces; engine/run/egdb) -------------------------------------------
  // R.probe(variant, fen) -> Promise<{result: 'win'|'loss'|'draw'|'none', dist}> for the side to move in the FEN.
  // Runs in a worker of its own, so a search of the analysis worker is never interrupted; the requests are queued.
  // `variant` is a site key (only 'frisian8' has databases; the others resolve to 'none').
  var probeWorker = null, probeChain = Promise.resolve();

  // lidraughts FEN "W:W..:B..:+<black count><square>+<white count><square>" -> "<square>:<count>" per side
  function kingCounters(fen) {
    var parts = fen.split(':'), last = parts[parts.length - 1], out = {};
    if (parts.length < 4 || last.indexOf('+') !== 0) return out;
    var pm = last.split('+').filter(function (e) { return e.length !== 0; });
    if (pm.length !== 2) return out;
    var wc = parseInt(pm[1].slice(0, 1), 10), bc = parseInt(pm[0].slice(0, 1), 10);
    if (wc > 0) out.white = pm[1].slice(1) + ':' + wc;
    if (bc > 0) out.black = pm[0].slice(1) + ':' + bc;
    return out;
  }

  function probeOne(fen) {
    if (!probeWorker) {
      probeWorker = new EngineWorker();
      probeWorker.postMessage('set-param name=variant value=frisian8');
    }
    var w = probeWorker;
    return new Promise(function (resolve) {
      var kc = kingCounters(fen);
      var clean = fen.split(':').slice(0, 3).join(':');
      var line = 'probe fen=' + clean + (kc.white ? ' white-king=' + kc.white : '') + (kc.black ? ' black-king=' + kc.black : '');
      var timer = setTimeout(function () { w.removeEventListener('message', onMsg); resolve({ result: 'none' }); }, 20000);
      function onMsg(e) {
        var m = /^probe result=(\w+)(?: dist=(\d+))?/.exec(e.data);
        if (typeof e.data !== 'string' || !(m || /^error/.test(e.data))) return;
        clearTimeout(timer);
        w.removeEventListener('message', onMsg);
        resolve(m ? { result: m[1], dist: m[2] ? parseInt(m[2], 10) : 0 } : { result: 'none' });
      }
      w.addEventListener('message', onMsg);
      w.postMessage(line);
    });
  }

  R.probe = function (variant, fen) {
    if ((R.siteVariants[variant] || variant) !== 'frisian8' || !R.probeFiles.frisian8) {
      return Promise.resolve({ result: 'none' });
    }
    var job = probeChain.then(function () { return probeOne(fen); });
    probeChain = job.catch(function () {});
    return job;
  };

  // ---- pattern terms (Frisian 10 x 10; engine/run/src/terms.cpp, the Hub command "terms") -------------------------
  // R.evalTerms(variant, fen) -> Promise<{total, pattern, material, wolf, promo, bias, kings, units, windows: [9], control: [50]}>
  // or null,
  // in men from White's point of view. Runs in a worker of its own (the analysis worker may be searching).
  var termsWorker = null, termsChain = Promise.resolve();

  // "1,5,40" -> [1, 5, 40]; "" -> []
  function nums(s) {
    return s.length ? s.split(',').map(Number) : [];
  }

  function termsOne(fen) {
    if (!termsWorker) {
      termsWorker = new EngineWorker();
      termsWorker.postMessage('set-param name=variant value=frisian10');
    }
    var w = termsWorker;
    return new Promise(function (resolve) {
      var terms = null, control = null, windows = null, active = { windows: [], kings: [] };
      var timer = setTimeout(function () { done(null); }, 20000);
      function done(r) {
        clearTimeout(timer);
        w.removeEventListener('message', onMsg);
        resolve(r);
      }
      function onMsg(e) {
        if (typeof e.data !== 'string') return;
        if (/^error/.test(e.data)) return done(null);
        var t = /^terms total=(\S+) pattern=(\S+) material=(\S+) wolf=(\S+) promo=(\S+) bias=(\S+) kings=(\S+) units=(\S+)/.exec(e.data);
        if (t) terms = { total: +t[1], pattern: +t[2], material: +t[3], wolf: +t[4], promo: +t[5], bias: +t[6], kings: +t[7], units: +t[8] };
        var win = /^windows values="([^"]*)"/.exec(e.data);
        if (win) windows = win[1].split(',').map(Number);
        var a = /^active window=(\d+) index=(\d+) share="([^"]*)" squares="([^"]*)" white="([^"]*)" black="([^"]*)"/.exec(e.data);
        if (a) active.windows[+a[1]] = { index: +a[2], share: +a[3], squares: nums(a[4]), white: nums(a[5]), black: nums(a[6]) };
        var k = /^active king colour=(white|black) square=(\d+) share="([^"]*)"/.exec(e.data);
        if (k) active.kings.push({ colour: k[1], square: +k[2], share: +k[3] });
        var c = /^control values="([^"]*)"/.exec(e.data);
        if (c) control = c[1].split(',').map(Number);
        if (terms && windows && control) {
          terms.windows = windows;
          terms.control = control;
          terms.active = active;
          done(terms);
        }
      }
      w.addEventListener('message', onMsg);
      w.postMessage('terms fen=' + fen.split(':').slice(0, 3).join(':'));
    });
  }

  R.evalTerms = function (variant, fen) {
    if ((R.siteVariants[variant] || variant) !== 'frisian10' || !R.variantFiles.frisian10) {
      return Promise.resolve(null);
    }
    var job = termsChain.then(function () { return termsOne(fen); });
    termsChain = job.catch(function () {});
    return job;
  };

  // R.evalPatterns(variant) -> Promise<{windows: [{squares: [8 dense], values: [6561]}], kings: [100], bias} or null>
  // (the Hub command "patterns": the linear value of every pattern of the 10 x 10 network, in men, for the side to move)
  function patternsOne() {
    if (!termsWorker) {
      termsWorker = new EngineWorker();
      termsWorker.postMessage('set-param name=variant value=frisian10');
    }
    var w = termsWorker;
    return new Promise(function (resolve) {
      var windows = [], kings = null, bias = null;
      var timer = setTimeout(function () { done(null); }, 60000);
      function done(r) {
        clearTimeout(timer);
        w.removeEventListener('message', onMsg);
        resolve(r);
      }
      function onMsg(e) {
        if (typeof e.data !== 'string') return;
        if (/^error/.test(e.data)) return done(null);
        var s = /^patterns window=(\d+) squares="([^"]*)"/.exec(e.data);
        if (s) windows[+s[1]] = { squares: s[2].split(',').map(Number), values: null };
        var v = /^patterns window=(\d+) values="([^"]*)"/.exec(e.data);
        if (v && windows[+v[1]]) windows[+v[1]].values = v[2].split(',').map(Number);
        var k = /^patterns kings values="([^"]*)"/.exec(e.data);
        if (k) kings = k[1].split(',').map(Number);
        var b = /^patterns bias=(\S+)/.exec(e.data);
        if (b) bias = +b[1];
        if (kings && bias !== null && windows.length === 9 && windows.every(function (x) { return x && x.values; })) {
          done({ windows: windows, kings: kings, bias: bias });
        }
      }
      w.addEventListener('message', onMsg);
      w.postMessage('patterns');
    });
  }

  R.evalPatterns = function (variant) {
    if ((R.siteVariants[variant] || variant) !== 'frisian10' || !R.variantFiles.frisian10) {
      return Promise.resolve(null);
    }
    var job = termsChain.then(patternsOne);
    termsChain = job.catch(function () {});
    return job;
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
    this.variant = null;        // rún variant set by the last "set-param name=variant" line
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

  // a data file whose download failed is tried once more after a second (dataFile drops failed loads from its cache)
  function dataFileRetry(file) {
    return dataFile(file).catch(function () {
      return new Promise(function (resolve) { setTimeout(resolve, 1000); }).then(function () { return dataFile(file); });
    });
  }

  EngineWorker.prototype.post = function (line) {
    var self = this;
    var m = /^\s*set-param\s+name=variant\s+value=(\S+)/.exec(line);
    if (m) this.variant = m[1];
    var files = filesFor(line, this.variant).filter(function (f) { return !self.sent[f]; });
    if (!files.length && !this.chain) return this.worker.postMessage(line);
    files.forEach(function (f) { self.sent[f] = true; });
    var loads = Promise.all(files.map(dataFileRetry));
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
