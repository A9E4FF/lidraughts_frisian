// lidraughts_frisian: Web Worker side of the rún WebAssembly build (engine/run/wasm, prepended with --pre-js).
// Same message interface as lidraughts' Scan workers (public/vendor/scan/scan_*.wasm.js):
//   page -> worker: one Hub command line per message ("hub", "init", "pos ...", "go analyze", "stop", ...), or 'quit'
//   worker -> page: one engine output line per message ("id ...", "ready", "info ...", "done move=...")
// Extra, sent only by run-engine.js before the Hub lines that need it:
//   page -> worker: {runFile: "eval_frisian10.net", data: Uint8Array} writes data/<runFile> for the next "init";
//   {runFile: "egdb_frisian8", data} unpacks the 8x8 endgame databases into /egdb/frisian8 for "probe".
var Module = typeof Module !== 'undefined' ? Module : {};
(function () {
  var queue = [];

  function writeFile(msg) {
    if (msg.runFile === 'egdb_frisian8') return unpackEgdb(msg.data);
    FS.mkdirTree('/data');
    FS.writeFile('/data/' + msg.runFile, msg.data);
  }

  // endgame databases (lidraughts_frisian, pack.js): u8 name length, name, u32 LE size, bytes; repeated
  function unpackEgdb(bytes) {
    var dir = '/egdb/frisian8';
    FS.mkdirTree(dir);
    var i = 0;
    while (i < bytes.length) {
      var n = bytes[i]; i += 1;
      var name = '';
      for (var k = 0; k < n; k++) name += String.fromCharCode(bytes[i + k]);
      i += n;
      var size = (bytes[i] | (bytes[i + 1] << 8) | (bytes[i + 2] << 16) | (bytes[i + 3] << 24)) >>> 0;
      i += 4;
      FS.writeFile(dir + '/' + name, bytes.subarray(i, i + size));
      i += size;
    }
  }

  function handle(msg) {
    if (typeof msg === 'string') Module.ccall('scan_command', 'number', ['string'], [msg]);
    else if (msg && msg.runFile) writeFile(msg);
  }

  onmessage = function (e) {
    if (e.data === 'quit') close();
    else if (queue !== null) queue.push(e.data);
    else handle(e.data);
  };

  Module['arguments'] = ['hub'];
  Module['print'] = function (line) { postMessage(line); };
  Module['printErr'] = function (line) { postMessage(line); };
  Module['onRuntimeInitialized'] = function () {
    // before main(): files first, then the queued Hub lines, which the Hub loop reads once main() starts
    var q = queue;
    queue = null;
    for (var i = 0; i < q.length; i++) handle(q[i]);
  };
})();
