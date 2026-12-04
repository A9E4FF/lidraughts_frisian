/*
 * Play mode of the local site (task L4): play a whole game against rún from the analysis board.
 *
 * Plain ES5, loaded before local.js. The game runs in the board's own "practice with computer" mode
 * (ui/analyse/src/practice): the computer answers with the engine's evaluation (ceval, rún through
 * window.RunEngine), and the board's practice box shows the result. This file only:
 *  - adds the start panel (variant, colour, strength, time per move, New game) to the side,
 *  - sets the search depth (strength) in place of practice mode's depths, and plays rún's best move so far
 *    when the time per move is up (rún searches by depth, so the time limit is kept here),
 *  - plays a random first move when the engine moves first, so that games do not all open alike,
 *  - stops the engine when the game is over.
 * The board's own markup and styles are used; no UI is rebuilt.
 */
(function() {
  'use strict';

  var li = window.lidraughts, R = window.DraughtsRules, $ = window.jQuery;

  // Strength is the search depth of rún (as on the gh-pages Play Engine tab: "Strength (search depth)"),
  // and the time per move caps the search, so a high depth never keeps the player waiting for long.
  var DEPTHS = [4, 6, 8, 10, 12, 16]; // the board's engine stops at depth 16
  var SECONDS = [1, 2, 5, 10, 30];
  var DEFAULT_DEPTH = 6, DEFAULT_SECONDS = 5;

  var game = null;     // the game being played: { ctrl, variant, human, depth }

  // settings of the game: the page URL (?variant=&colour=&depth=&seconds=), set by New game
  function urlParam(name) {
    var m = new RegExp('[?&]' + name + '=([a-z0-9]+)').exec(location.search);
    return m ? m[1] : null;
  }

  function variantByKey(key) {
    var vs = R.variants().filter(function(v) { return v.key === key; });
    return vs[0];
  }

  function esc(s) {
    return String(s).replace(/[&<>"]/g, function(c) {
      return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c];
    });
  }

  // ----- panel -----

  function panelHtml(variants, current) {
    var vopts = variants.map(function(v) {
      return '<option value="' + esc(v.key) + '"' + (v.key === current.key ? ' selected' : '') + '>' + esc(v.name) + '</option>';
    }).join('');
    var dopts = DEPTHS.map(function(d) {
      return '<option value="' + d + '"' + (d === DEFAULT_DEPTH ? ' selected' : '') + '>Depth ' + d + '</option>';
    }).join('');
    var sopts = SECONDS.map(function(n) {
      return '<option value="' + n + '"' + (n === DEFAULT_SECONDS ? ' selected' : '') + '>' + n + (n === 1 ? ' second' : ' seconds') + '</option>';
    }).join('');
    return '<section class="local-play practice-box sub-box">' +
      '<div class="title">Play against rún</div>' +
      '<div class="local-play__form">' +
      '<label>Variant <select name="variant">' + vopts + '</select></label> ' +
      '<label>Colour <select name="colour">' +
        '<option value="white">White</option><option value="black">Black</option><option value="random">Random</option>' +
      '</select></label> ' +
      '<label>Strength <select name="depth">' + dopts + '</select></label> ' +
      '<label>Time per move <select name="seconds">' + sopts + '</select></label> ' +
      '<button type="button" class="button new-game">New game</button>' +
      '</div>' +
      '<div class="local-play__status"></div>' +
      '</section>';
  }

  function mount(side, variants, current) {
    side.find('.local-play').remove();
    side.append(panelHtml(variants, current));
  }

  function status(text) {
    $('.local-play__status').text(text || '');
  }

  // Delegated, so that it works for the panel of every board the page builds.
  $(document).on('click', '.local-play button.new-game', function() {
    var $p = $(this).closest('.local-play'),
      key = $p.find('select[name=variant]').val(),
      colour = $p.find('select[name=colour]').val(),
      depth = $p.find('select[name=depth]').val(),
      seconds = $p.find('select[name=seconds]').val();
    if (colour === 'random') colour = Math.random() < 0.5 ? 'white' : 'black';
    // New game starts the page again with the new settings: the board's layout hacks cannot be
    // restarted in place (ui/analyse/src/gridHacks.ts keeps references to the old board)
    window.location.search = '?variant=' + encodeURIComponent(key) + '&colour=' + colour + '&depth=' + depth + '&seconds=' + seconds;
  });

  // ----- game -----

  // Every legal first move of the variant (no captures are possible in the start position).
  // Found by asking the rules module, so no move list is hard-coded.
  function legalFirstMoves(v) {
    var size = [].concat(v.board.size), n = size[0] * size[1] / 2, out = [], o, d; // squares: 8x8 has 32, 10x10 50, 12x12 72
    for (o = 1; o <= n; o++) {
      for (d = 1; d <= n; d++) {
        if (o === d) continue;
        try {
          var a = R.anaMove({ variant: v.key, fen: v.initialFen, path: '', orig: String(o), dest: String(d) });
          if (a && a.t === 'node') out.push(o + '-' + d);
        } catch (e) { /* not a legal move shape */ }
      }
    }
    return out;
  }

  function stopGame() {
    if (game && game.ctrl) {
      try { game.ctrl.ceval.stop(); } catch (e) { /* engine not started */ }
      game.ctrl.practice = undefined;
    }
    game = null;
  }

  // a value from the URL, only if it is one of the choices of the panel
  function clampChoice(n, choices, fallback) {
    return choices.indexOf(n) >= 0 ? n : fallback;
  }

  // Called by local.js after each board start (and on New game).
  function attach(ctrl, variant, orientation) {
    // play mode only when a game was asked for (New game sets ?depth=); plain analysis is unchanged
    if (!urlParam('depth')) { game = null; return; }
    var v = variantByKey(variant.key || variant);
    var depth = clampChoice(parseInt(urlParam('depth'), 10), DEPTHS, DEFAULT_DEPTH);
    var seconds = clampChoice(parseInt(urlParam('seconds'), 10), SECONDS, DEFAULT_SECONDS);
    game = { ctrl: ctrl, variant: v, human: orientation || 'white', depth: depth, seconds: seconds };
    // practice mode asks this for the depth at which the computer may move (see ui/analyse/src/practice)
    ctrl.practiceDepth = function() { return depth; };
    status('You play ' + (game.human === 'white' ? 'White' : 'Black') + ', strength: depth ' + depth + ', ' + seconds + ' s per move.');

    var first = ctrl.turnColor() !== game.human; // the engine moves first
    var begin = function() {
      if (!game || game.ctrl !== ctrl) return;
      if (ctrl.node.ply === 0 && first) {
        // the engine's side moves first: a random legal opening move, so games vary
        var moves = legalFirstMoves(v);
        if (moves.length) {
          var pick = moves[Math.floor(Math.random() * moves.length)].split('-');
          ctrl.sendMove(pick[0], pick[1]); // a plain move: orig and dest (playUci wants a capture-style uci)
        }
        return setTimeout(begin, 50);
      }
      ctrl.togglePractice();
      watch();
    };
    setTimeout(begin, 0);
  }

  function watch() {
    var g = game;
    if (!g) return;
    var ctrl = g.ctrl;
    var thinkingNode = null, thinkingSince = 0;
    var timer = setInterval(function() {
      if (game !== g) return clearInterval(timer);
      var over = ctrl.gameOver();
      if (over || ctrl.node.threefold) {
        clearInterval(timer);
        ctrl.ceval.stop();
        status('Game over.');
        return;
      }
      // time per move: rún searches by depth, so when the time is up the best move found so far is played
      // (practice mode plays by itself as soon as the depth is reached; whichever comes first)
      if (ctrl.turnColor() === g.human) { thinkingNode = null; return; }
      if (thinkingNode !== ctrl.node) { thinkingNode = ctrl.node; thinkingSince = Date.now(); return; }
      var ev = ctrl.node.ceval;
      if (Date.now() - thinkingSince >= g.seconds * 1000 && ev && ev.depth >= 2 && ev.pvs && ev.pvs.length) {
        thinkingNode = null;
        ctrl.playBestMove();
      }
    }, 250);
  }

  function detach() {
    stopGame();
  }

  li.localPlay = {
    mount: mount,
    attach: attach,
    detach: detach,
    DEPTHS: DEPTHS,
    SECONDS: SECONDS
  };
})();
