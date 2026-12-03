/*
 * Local shell around lidraughts' own analysis board (task L2).
 *
 * Loaded after lidraughts.site.js, draughts-rules.min.js and lidraughts.analyse.js on a page that is
 * opened from disk. It does what the server does for /analysis (UserAnalysis controller,
 * userAnalysis.scala, startUserAnalysis in ui/site/src/main.js), without a server:
 *  - builds the user-analysis JSON for a synthetic game from the variant's start position,
 *  - fills the variant menu (the same mselect markup as userAnalysis.scala) from DraughtsRules,
 *  - replaces the socket with an adapter that answers anaDests / anaMove with DraughtsRules
 *    (the Scala.js build of modules/draughts) and ignores everything else.
 * ui/analyse itself is unchanged. Plain ES5, no modules: it must run from file://.
 */
(function() {
  'use strict';

  var li = window.lidraughts, R = window.DraughtsRules, $ = window.jQuery;

  // ----- site helpers that assume a server -----

  // Assets live next to index.html, under assets/ (no version prefix, no domain).
  li.assetUrl = function(path) {
    return 'assets/' + path;
  };
  // The analysis engine is rún (engine/run-engine.js, WebAssembly), not Scan: ui/ceval starts it through
  // window.RunEngine, and shows this name next to the evaluation.
  li.engineName = 'rún';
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

  // ----- variants -----

  var frisianIcon = "'"; // PerfType.Frisian.iconChar

  function iconOf(v) {
    // views: PerfType.iconByVariant (variants without a perf type fall back to 'C')
    return (v.key.indexOf('frisian') === 0 || v.key === 'maleys') ? frisianIcon : 'C';
  }

  function visibleVariants() {
    return R.variants().filter(function(v) {
      return v.visible;
    });
  }

  function requestedVariant(variants) {
    var m = /[?&]variant=([a-z0-9]+)/.exec(location.search), key = m && m[1];
    for (var i = 0; i < variants.length; i++)
      if (variants[i].key === key) return variants[i];
    return variants[0];
  }

  // views.html.base.bits.mselect, as rendered by userAnalysis.scala
  function variantMenu(current, variants) {
    var id = 'mselect-analyse-variant';
    var items = variants.map(function(v) {
      return $('<a>')
        .attr('data-icon', iconOf(v))
        .attr('href', '?variant=' + v.key)
        .toggleClass('current', v.key === current.key)
        .text(v.name);
    });
    return $('<div class="mselect">').append(
      $('<input type="checkbox" class="mselect__toggle fullscreen-toggle" autocomplete="off">').attr('id', id),
      $('<label class="mselect__label">').attr('for', id).append(
        $('<span class="text">').attr('data-icon', iconOf(current)).text(current.name)
      ),
      $('<label class="fullscreen-mask">').attr('for', id),
      $('<nav class="mselect__list">').append(items)
    );
  }

  // ----- user analysis JSON (round JsonView.userAnalysisJson + RoundApi.withTree) -----

  function captureLength(dests) {
    var m = /^#(\d+) /.exec(dests || '');
    return m ? parseInt(m[1], 10) : 0;
  }

  function userAnalysisData(v) {
    var fen = v.initialFen,
      turn = fen.charAt(0) === 'B' ? 'black' : 'white',
      dests = R.dests(v.key, fen, '').dests;
    return {
      game: {
        id: 'synthetic',
        variant: {
          key: v.key,
          name: v.name,
          short: v.short,
          gameType: v.gameType,
          board: v.board
        },
        initialFen: fen,
        fen: fen,
        turns: 0,
        player: turn,
        status: { id: 10, name: 'created' }
      },
      player: { id: null, color: 'white' },
      opponent: { color: 'black', ai: null },
      orientation: 'white',
      // Pref.default, except field numbers (Frisian notation) instead of algebraic coordinates
      pref: {
        animationDuration: 300,
        coords: 2,
        moveEvent: 2,
        resizeHandle: 1,
        highlight: true,
        destination: true,
        draughtsResult: true,
        showKingMoves: true
      },
      path: 0,
      userAnalysis: true,
      isAnon: true,
      treeParts: [{
        ply: 0,
        fen: fen,
        captLen: captureLength(dests)
      }]
    };
  }

  // ----- socket adapter -----

  function makeSocket(receive) {
    var handlers = {
      anaDests: R.anaDests,
      anaMove: R.anaMove
    };
    return {
      send: function(t, d) {
        var handler = handlers[t];
        if (!handler) return; // startWatching, evalGet, evalPut, forecasts, ...: nothing to do locally
        var answer = handler(d);
        // the server answers asynchronously; keep that order of events
        Promise.resolve().then(function() {
          receive(answer.t, answer.d);
        });
      }
    };
  }

  // ----- boot (startUserAnalysis in ui/site/src/main.js) -----

  $(function() {
    var variants = visibleVariants(),
      variant = requestedVariant(variants),
      analyse;
    document.title = li.trans(window.lidraughtsLocal.i18n).noarg('analysis') + ' • ' + variant.name;
    $('main.analyse .analyse__side').append(variantMenu(variant, variants));
    // ui/site's handler for .mselect is bound in an idle callback; the checkbox toggles it anyway.

    var socket = makeSocket(function(t, d) {
      analyse.socketReceive(t, d);
    });
    li.socket = socket;

    var cfg = {
      data: userAnalysisData(variant),
      i18n: window.lidraughtsLocal.i18n,
      explorer: { endpoint: '', tablebaseEndpoint: '' },
      initialPly: 'url',
      socketSend: socket.send
    };
    cfg.trans = li.trans(cfg.i18n);
    cfg.$side = $('.analyse__side').clone();
    analyse = window.LidraughtsAnalyse.start(cfg);
    li.localAnalyse = analyse; // handle for tests
  });
})();
