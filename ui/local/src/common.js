/*
 * Shared by every page of the local site (task L3): what the server would otherwise provide.
 * Loaded after lidraughts.site.js and draughts-rules.min.js, before the page's own script.
 * Plain ES5, no modules: it must run from file://.
 */
(function() {
  'use strict';

  var li = window.lidraughts, $ = window.jQuery;

  // Assets live next to index.html, under assets/ (no version prefix, no domain).
  li.assetUrl = function(path) {
    return 'assets/' + path;
  };
  // The default site socket would try to connect to /socket/v3.
  window.customWS = true;
  // No server to talk to: only scripts may be loaded (they go through <script> tags, which work
  // from file://). Everything else (/pref/zoom, /analysis/pdn, explorer, ...) is dropped quietly.
  $.ajaxPrefilter(function(opts, _orig, jqXHR) {
    if (opts.dataType !== 'script') jqXHR.abort();
  });
  // Browsers block XHR to file:// URLs, which Howler's Web Audio loader uses. HTML5 audio works.
  if (window.Howl) {
    var Howl = window.Howl;
    window.Howl = function(o) {
      o.html5 = true;
      return new Howl(o);
    };
    window.Howl.prototype = Howl.prototype;
  }
})();

// Text of the local pages: the English strings are in ui/local/build.js (LOCAL_TEXT), and the
// build fails when a translated string used here has no entry there.
(function() {
  'use strict';
  window.lidraughtsLocal = window.lidraughtsLocal || {};
  window.lidraughtsLocal.t = function(key, args) {
    var s = (window.lidraughtsLocal.text || {})[key] || key;
    if (args) for (var k in args) s = s.replace('{' + k + '}', args[k]);
    return s;
  };
})();
