/*
 * Local shell around lidraughts' own analysis board (tasks L2, L3).
 *
 * Loaded after lidraughts.site.js, draughts-rules.min.js, lidraughts.analyse.js and the shared
 * scripts (common.js, start.js, links.js) on a page that is opened from disk. It does what the
 * server does for /analysis (UserAnalysis controller, userAnalysis.scala, startUserAnalysis in
 * ui/site/src/main.js), without a server:
 *  - builds the user-analysis JSON from the start state (start.js): a variant's start position,
 *    a position from ?fen=, or a game from #pdn=,
 *  - fills the variant menu (the same mselect markup as userAnalysis.scala) from DraughtsRules,
 *  - replaces the socket with an adapter that answers anaDests / anaMove with DraughtsRules
 *    (the Scala.js build of modules/draughts) and ignores everything else.
 * ui/analyse itself is unchanged. Plain ES5, no modules: it must run from file://.
 */
(function() {
  'use strict';

  var li = window.lidraughts, $ = window.jQuery, L = window.lidraughtsLocal;

  // The analysis engine is rún (engine/run-engine.js, WebAssembly), not Scan: ui/ceval starts it through
  // window.RunEngine, and shows this name next to the evaluation.
  li.engineName = 'rún';

  var frisianIcon = "'"; // PerfType.Frisian.iconChar

  function iconOf(v) {
    // views: PerfType.iconByVariant (variants without a perf type fall back to 'C')
    return (v.key.indexOf('frisian') === 0 || v.key === 'maleys') ? frisianIcon : 'C';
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

  // ?colour=black puts Black at the bottom (play mode, ui/local/src/play.js)
  function colourAtBottom() {
    return /[?&]colour=black\b/.test(location.search) ? 'black' : 'white';
  }

  function userAnalysisData(start) {
    var v = start.variant,
      fen = start.fen || v.initialFen,
      turn = fen.charAt(0) === 'B' ? 'black' : 'white';
    return {
      game: {
        id: 'synthetic',
        variant: {
          key: v.key,
          name: v.name,
          short: v.short,
          // the PDN GameType the site writes (40,W,8,8,N2,0 for 8x8; see Helpers.variantJson)
          gameType: v.pdnGameType,
          board: v.board
        },
        initialFen: fen,
        fen: fen,
        turns: 0,
        player: turn,
        status: { id: 10, name: 'created' }
      },
      player: { id: null, color: colourAtBottom() },
      opponent: { color: colourAtBottom() === 'black' ? 'white' : 'black', ai: null },
      orientation: colourAtBottom(),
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
      treeParts: start.treeParts
    };
  }

  // ----- socket adapter -----

  function makeSocket(receive) {
    var handlers = {
      anaDests: R().anaDests,
      anaMove: R().anaMove
    };
    return {
      send: function(t, d) {
        // computer analysis of the whole game: rún on each mainline position (analysis.js)
        if (t === 'requestAnalysis') {
          if (li.localGameAnalysis && li.localAnalyse) li.localGameAnalysis(li.localAnalyse.ctrl(), li.localAnalyse.redraw);
          return;
        }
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

  function R() {
    return window.DraughtsRules;
  }

  // ----- boot (startUserAnalysis in ui/site/src/main.js) -----

  $(function() {
    var start = L.start,
      variant = start.variant,
      analyse;
    document.title = li.trans(L.i18n).noarg('analysis') + ' • ' + variant.name;
    $('main.analyse .analyse__side').append(variantMenu(variant, start.variants));
    // play-mode panel (ui/local/src/play.js), part of the side the board clones below
    if (li.localPlay) li.localPlay.mount($('main.analyse .analyse__side'), start.variants, variant);
    // ui/site's handler for .mselect is bound in an idle callback; the checkbox toggles it anyway.

    var socket = makeSocket(function(t, d) {
      analyse.socketReceive(t, d);
    });
    li.socket = socket;

    var cfg = {
      data: userAnalysisData(start),
      i18n: L.i18n,
      explorer: { endpoint: '', tablebaseEndpoint: '' },
      // a game from a PDN opens at its last position, a position at its start
      initialPly: start.pdn ? 'last' : 'url',
      socketSend: socket.send
    };
    cfg.trans = li.trans(cfg.i18n);
    cfg.$side = $('.analyse__side').clone();
    analyse = window.LidraughtsAnalyse.start(cfg);
    li.localAnalyse = analyse; // handle for tests
    if (li.localPlay) li.localPlay.attach(analyse.ctrl(), variant, colourAtBottom());
    if (li.localGameAnalysisPanel) li.localGameAnalysisPanel.mount($('main.analyse .analyse__side'), analyse);
    // the PDN box is filled by the view's patch: one redraw at boot shows the game or position
    analyse.redraw();
  });
})();
