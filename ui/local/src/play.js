/*
 * The play page of the local site (task L4): a game against rún on lidraughts' own round page.
 *
 * The server's round page (app/views/round/player.scala) boots LidraughtsRound with the game data, the
 * translations and a socket. Here the same bundle (lidraughts.round.js) gets:
 *  - a game of the same shape as the server's round JSON (RoundData): a synthetic game at the variant's
 *    start position, the player's colour, and rún as the opponent (opponent.ai),
 *  - a socket that answers the round's messages like the server does: a 'move' from the player is checked
 *    with DraughtsRules (anaMove) and answered with the 'move' message the server pushes back; rún's move
 *    comes from its own search (RunEngine, the Scan/Hub protocol); a 'resign' ends the game with 'endData'.
 *
 * Rules of the game (rules module, DraughtsRules.situation): no legal move ends the game with the other side
 * as winner; the site's own draws (the king-move rules of Frisian) end it as a draw. Repetition is not a draw.
 *
 * The side panel (New game: variant, colour, strength, time per move) and the link to the analysis board
 * after the game are added here; everything else is the round page's own markup and behaviour.
 * Plain ES5 with no modules: it must run from file://.
 */
(function() {
  'use strict';

  var li = window.lidraughts, R = window.DraughtsRules, $ = window.jQuery, L = window.lidraughtsLocal;
  var t = function(key, args) { return L.t(key, args); };

  // Strength is rún's search depth (as on the gh-pages Play Engine tab); the time per move caps the search,
  // so that a high depth does not keep the player waiting for long.
  // The choices and defaults of the gh-pages play window (FrisianDraughts/play): strength 5 to 20, time per move.
  var DEPTHS = [5, 8, 10, 12, 15, 20];
  var SECONDS = [2, 5, 10, 30];
  var DEFAULT_DEPTH = 20, DEFAULT_SECONDS = 5;

  // The opening book (book_frisian10) exists for Frisian 10 x 10 only. With book on, rún plays its book moves
  // (best move, book-margin 0); a random book position lets it pick among the book moves (book-ply and
  // book-margin as the engine's readme recommends for Frisian), so that games do not all open alike.
  var BOOK_VARIANTS = { frisian: true };
  var RANDOM_BOOK = { ply: 10, margin: 10 };

  // rún's name in the Scan protocol: the variant keys that RunEngine knows (window.RunEngine.siteVariants)
  var RUN_VARIANTS = { frisian8: 'frisian8', frisian: 'frisian10', frisian12: 'frisian12', maleys: 'maleys10' };

  // Pref.default of the round page, with field numbers (coordSystem 0) as the analysis board uses
  var PREF = {
    animationDuration: 300, blindfold: false, clockBar: false, clockSound: false, clockTenths: 0,
    confirmResign: true, coords: 2, coordSystem: 0, destination: true, enablePremove: false,
    highlight: true, is3d: false, keyboardMove: false, moveEvent: 2, replay: 2, draughtsResult: true,
    showCaptured: true, showKingMoves: true, submitMove: false, resizeHandle: 1
  };

  var STATUS_STARTED = { id: 20, name: 'started' };
  var STATUS_MATE = { id: 30, name: 'mate' };
  var STATUS_RESIGN = { id: 31, name: 'resign' };
  var STATUS_DRAW = { id: 34, name: 'draw' };

  var game = null;     // the game in progress (see start())
  var engine = null;   // rún's search (see Engine)
  var book = { use: false, random: false };  // the opening book settings of this game (see start)
  var round = null;    // the round page's API (LidraughtsRound.app)

  // ----- settings: the page address, set by New game (?variant=&colour=&depth=&seconds=) -----

  function param(name) {
    var m = new RegExp('[?&]' + name + '=([a-z0-9]+)').exec(location.search);
    return m ? m[1] : null;
  }

  function pick(value, choices, fallback) {
    var n = parseInt(value, 10);
    return choices.indexOf(n) >= 0 ? n : fallback;
  }

  function inRange(value, min, max, fallback) {
    var n = parseInt(value, 10);
    return n >= min && n <= max ? n : fallback;
  }

  function esc(s) {
    return String(s).replace(/[&<>"]/g, function(c) {
      return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c];
    });
  }

  function variantByKey(variants, key) {
    for (var i = 0; i < variants.length; i++) if (variants[i].key === key) return variants[i];
    return null;
  }

  // ----- the game's data in the shape of the round page's JSON (RoundData) -----

  function roundData(v, fen, human, depth) {
    var engineColour = human === 'white' ? 'black' : 'white';
    var toMove = fen.charAt(0) === 'B' ? 'black' : 'white';
    var data = {
      game: {
        id: 'local',
        variant: { key: v.key, name: v.name, short: v.short, board: v.board, gameType: v.pdnGameType },
        initialFen: fen,
        fen: fen,
        player: toMove,
        turns: R.ply(v.key, fen),
        status: STATUS_STARTED,
        source: 'ai',
        rated: false,
        startedAtTurn: 0
      },
      player: { color: human, spectator: false, version: 0, onGame: true, name: t('you') },
      opponent: { color: engineColour, ai: depth, onGame: true },
      steps: [{ ply: R.ply(v.key, fen), fen: fen, san: '', uci: '' }],
      pref: PREF,
      url: { socket: '', round: '' },
      correspondence: undefined,
      possibleMoves: undefined
    };
    if (toMove === human) {
      var sit = R.situation(v.key, fen);
      data.possibleMoves = roundDests(sit);
      data.captureLength = captureLength(sit) || undefined;
    }
    return data;
  }

  // The round page's dests (JsonView.possibleMoves): for each piece its square and the squares it can
  // reach, all as two-digit field numbers ("2117 2217 2218" = 21 to 17, 22 to 17 and 18). The rules'
  // anaDests answer uses one-letter squares, so the moves come from the rules' situation instead.
  function roundDests(sit) {
    var by = {}, order = [];
    sit.moves.forEach(function(m) {
      var from = pad2(m.orig), to = pad2(m.dest);
      if (!by[from]) { by[from] = []; order.push(from); }
      if (by[from].indexOf(to) < 0) by[from].push(to);
    });
    return order.map(function(from) { return from + by[from].join(''); }).join(' ');
  }

  // the longest capture of the position, as the round page shows it (captLen); 0 when nothing is taken
  function captureLength(sit) {
    var n = 0;
    sit.moves.forEach(function(m) { if (m.taken && m.taken.length > n) n = m.taken.length; });
    return n;
  }

  function pad2(n) { return (n < 10 ? '0' : '') + n; }

  // ----- the socket: what the server does for the round page -----

  // The round page sends its messages through opts.socketSend, and gets the server's answers through
  // round.socketReceive. Answers are sent after the call that caused them, as the server's are.
  function later(type, data) {
    setTimeout(function() {
      if (round && game) round.socketReceive(type, data);
    }, 0);
  }

  function socketSend(type, d) {
    if (!game) return;
    if (type === 'move') humanMove(d && d.u);
    else if (type === 'resign') {
      if (game.over) return;
      finish({ winner: game.engine, status: STATUS_RESIGN });
    }
    // rep, flag, moretime, berserk, takeback and draw offers: nothing to answer on the local site
  }

  function humanMove(u) {
    if (!game || game.over || game.turn !== game.human || !u) return;
    // The round sends only the first and last square, which for a capture over several pieces is not one
    // jump. The move is the legal one from the rules with those squares (its uci has every square of the
    // capture), sent whole as rún's moves are (playLegal); a move that is not legal is refused below.
    var from = u.slice(0, 2), to = u.slice(2, 4);
    var legal = (R.situation(game.v.key, game.fen).moves || []).filter(function(m) {
      return pad2(m.orig) === from && pad2(m.dest) === to;
    });
    var m = legal[0];
    var res = R.anaMove(m ? {
      variant: game.v.key,
      fen: game.fen,
      path: '',
      orig: String(m.orig),
      dest: String(m.dest),
      uci: m.uci,
      fullCapture: m.uci.length > 4
    } : {
      variant: game.v.key,
      fen: game.fen,
      path: '',
      orig: from,
      dest: to
    });
    if (res.t !== 'node') {
      status(t('illegalMove', { error: String(res.d && res.d.error || res.d) }));
      return;
    }
    accept(res.d.node);
  }

  // A capture over several pieces is sent hop by hop, as the server's round does it: after each jump the
  // captured pieces stay on the board as ghosts (fen 'G' pieces), the mover goes on from the landing square,
  // and the last hop removes the ghosts. The round page moves the pieces of a message by its first and last
  // square only, so one message for the whole capture would show only the first jump.
  // Returns the hops (anaMove nodes, the last one is the move itself); [node] when it is one jump.
  function hopsOf(prevFen, node) {
    var sq = node.uci.match(/../g) || [];
    if (sq.length <= 2) return [node];
    var hops = [], fen = prevFen;
    for (var i = 1; i < sq.length; i++) {
      var res = R.anaMove({ variant: game.v.key, fen: fen, path: '', orig: sq[i - 1], dest: sq[i], fullCapture: true });
      if (res.t !== 'node') return [node];
      hops.push(res.d.node);
      fen = res.d.node.fen;
    }
    return fen === node.fen ? hops : [node];
  }

  // The round page's 'move' message for a node: its dests are the next moves of the side to move.
  function moveMessage(node, sit, ended) {
    return {
      ply: node.ply,
      uci: node.uci,
      san: node.san,
      fen: node.fen,
      dests: ended ? '' : roundDests(sit),
      captLen: captureLength(sit),
      status: ended ? ended.status : STATUS_STARTED,
      winner: ended ? ended.winner : undefined,
      check: false,
      threefold: false,
      wDraw: false,
      bDraw: false
    };
  }

  // Applies a move (a node of anaMove's answer) to the game and tells the round page about it.
  function accept(node) {
    var sideNow = node.fen.charAt(0) === 'B' ? 'black' : 'white';
    var hops = hopsOf(game.fen, node);
    game.fen = node.fen;
    game.turn = sideNow;
    game.sans.push(node.san);
    game.uci.push(node.uci);
    game.result = null;

    var sit = R.situation(game.v.key, node.fen);
    var ended = sit.end ? outcome(sit) : null;
    for (var i = 0; i < hops.length - 1; i++) {
      later('move', moveMessage(hops[i], R.situation(game.v.key, hops[i].fen), null));
    }
    later('move', moveMessage(node, sit, ended));
    // The round's move message moves the board by its first two squares only, so after a capture over
    // several pieces the board is set from the final position (its step), as the round does when the
    // user jumps to that ply. Without this the board shows one jump until the user goes back and forth.
    if (hops.length > 1) setTimeout(function() {
      if (game && round) li.pubsub.emit('jump', node.ply);
    }, 0);
    if (ended) finish(ended);
    else if (sideNow === game.engine) computerMove();
    else status(t('yourMove'));
  }

  // The result of a position where the side to move has no move, or the site's own draw rule applies.
  function outcome(sit) {
    if (sit.winner) return { winner: sit.winner, status: STATUS_MATE };
    return { winner: undefined, status: STATUS_DRAW };
  }

  function finish(ended) {
    game.over = true;
    game.result = ended.winner ? (ended.winner === 'white' ? '1-0' : '0-1') : '1/2-1/2';
    engine && engine.stop();
    later('endData', { winner: ended.winner, status: ended.status, boosted: false });
    status(t('gameOver'));
    showAfterGame();
  }

  // ----- rún's move -----

  function computerMove() {
    if (!game || game.over) return;
    status(t('thinking', { depth: game.depth }));
    engine.search(game.fen, game.depth, game.seconds, function(move) {
      if (!game || game.over) return;
      var m = move && legalMove(game.fen, move);
      if (!m) return status(t('engineFailed'));
      playLegal(m);
    }, function(depth) {
      if (game && !game.over) status(t('thinkingDepth', { depth: depth, max: game.depth }));
    });
  }

  // rún's move in the Scan notation: "32-28" for a step, "28x19x23" for a capture from 28 to 23 over 19
  // (the squares after the first are the captured pieces, see engine/run/protocol.txt). The move is the one of
  // the rules' list with the same from and to square and the same captured pieces, which gives its uci.
  function legalMove(fen, move) {
    var parts = move.split(/[-x]/).map(function(n) { return parseInt(n, 10); });
    var captured = parts.slice(2).sort(function(a, b) { return a - b; });
    var moves = R.situation(game.v.key, fen).moves;
    for (var i = 0; i < moves.length; i++) {
      var m = moves[i], taken = (m.taken || []).slice().sort(function(a, b) { return a - b; });
      if (m.orig === parts[0] && m.dest === parts[1] && taken.join(',') === captured.join(',')) return m;
    }
    return null;
  }

  // plays a legal move (an entry of the rules' situation) and answers it on the round page
  function playLegal(m) {
    var res = R.anaMove({
      variant: game.v.key,
      fen: game.fen,
      path: '',
      orig: String(m.orig),
      dest: String(m.dest),
      uci: m.uci,
      fullCapture: m.uci.length > 4
    });
    if (res.t !== 'node') return status(t('engineFailed'));
    accept(res.d.node);
    return true;
  }

  // Opening: when rún has the first move, a random legal move, so that games do not all open alike.
  function randomOpening() {
    var moves = R.situation(game.v.key, game.fen).moves;
    if (!moves || !moves.length) return false;
    return playLegal(moves[Math.floor(Math.random() * moves.length)]);
  }

  // ----- rún: the Scan/Hub protocol over RunEngine.createWorker() (see engine/run/protocol.txt) -----

  function scanFen(fen, size) {
    var pieces = [], parts = fen.split(':'), out = fen.charAt(0);
    for (var i = 0; i < parts.length; i++) {
      if (parts[i].length < 2) continue;
      var color = parts[i].charAt(0);
      if (color !== 'W' && color !== 'B') continue;
      var list = parts[i].slice(1).split(',');
      for (var k = 0; k < list.length; k++) {
        var p = list[k].charAt(0);
        if (p === 'K') pieces[parseInt(list[k].slice(1), 10) - 1] = color;
        else if (p !== 'G' && p !== 'P') pieces[parseInt(list[k], 10) - 1] = color.toLowerCase();
      }
    }
    for (var s = 0; s < size; s++) out += pieces[s] !== undefined ? pieces[s] : 'e';
    return out;
  }

  function Engine(v) {
    // squares of the board: a half of width times height (8x8 has 32, 10x10 50, 12x12 72)
    this.size = [].concat(v.board.size).reduce(function(a, b) { return a * b; }, 1) / 2;
    this.worker = window.RunEngine.createWorker();
    this.done = null;
    this.onInfo = null;
    this.limit = 0;
    var self = this;
    this.worker.addEventListener('message', function(e) { self.received(String(e.data)); }, true);
    this.send('hub');
    this.send('set-param name=variant value=' + RUN_VARIANTS[v.key]);
    this.send('init');
    // the book settings are sent after init: a new init resets the engine's options
    var useBook = BOOK_VARIANTS[v.key] && book.use;
    this.send('set-param name=book value=' + (useBook ? 'true' : 'false'));
    if (useBook && book.random) {
      this.send('set-param name=book-ply value=' + RANDOM_BOOK.ply);
      this.send('set-param name=book-margin value=' + RANDOM_BOOK.margin);
    } else if (useBook) {
      this.send('set-param name=book-margin value=0');
    }
  }

  Engine.prototype.send = function(cmd) {
    this.worker.postMessage(cmd);
  };

  Engine.prototype.received = function(line) {
    var info = /^info depth=(\d+)/.exec(line);
    if (info && this.onInfo) this.onInfo(parseInt(info[1], 10));
    var done = /^done move=(\S+)/.exec(line);
    if (done && this.done) {
      var cb = this.done;
      this.done = null;
      clearTimeout(this.limit);
      cb(done[1], this.depthSeen);
    }
  };

  // one search: the engine's move is passed to done once rún has searched to the depth or the time is up
  Engine.prototype.search = function(fen, depth, seconds, done, info) {
    var self = this;
    this.done = done;
    this.depthSeen = 0;
    this.onInfo = function(d) { self.depthSeen = d; if (info) info(d); };
    this.send('pos pos=' + scanFen(fen, this.size));
    this.send('level depth=' + depth);
    this.send('level move-time=' + seconds);
    this.send('go think');
    // rún stops by its own time limit; this is the safety net if it does not
    this.limit = setTimeout(function() {
      if (self.done === done) self.send('stop');
    }, seconds * 1000 + 3000);
  };

  Engine.prototype.stop = function() {
    if (this.done) this.send('stop');
    this.done = null;
    clearTimeout(this.limit);
  };

  Engine.prototype.destroy = function() {
    this.stop();
    this.worker.terminate();
  };

  // ----- the page -----

  function status(text) {
    $('.local-play__status').text(text || '');
  }

  function panelHtml(variants, v, colour, depth, seconds) {
    var bookOk = !!BOOK_VARIANTS[v.key];
    var checked = function(on) { return on ? ' checked' : ''; };
    var vopts = variants.map(function(x) {
      return '<option value="' + esc(x.key) + '"' + (x.key === v.key ? ' selected' : '') + '>' + esc(x.name) + '</option>';
    }).join('');
    var copts = [['white', t('white')], ['black', t('black')], ['random', t('random')]].map(function(c) {
      return '<option value="' + c[0] + '"' + (c[0] === colour ? ' selected' : '') + '>' + c[1] + '</option>';
    }).join('');
    var dopts = DEPTHS.map(function(d) {
      return '<option value="' + d + '"' + (d === depth ? ' selected' : '') + '>' + t('depth', { depth: d }) + '</option>';
    }).join('');
    var sopts = SECONDS.map(function(n) {
      return '<option value="' + n + '"' + (n === seconds ? ' selected' : '') + '>' + t('seconds', { n: n }) + '</option>';
    }).join('');
    return '<section class="box box-pad local-play">' +
      '<div class="title">' + t('playAgainstRun') + '</div>' +
      '<div class="local-play__form">' +
      '<label>' + t('variant') + ' <select name="variant">' + vopts + '</select></label>' +
      '<label>' + t('colour') + ' <select name="colour">' + copts + '</select></label>' +
      '<label>' + t('strength') + ' <select name="depth">' + dopts + '</select></label>' +
      '<label>' + t('timePerMove') + ' <select name="seconds">' + sopts + '</select></label>' +
      '<label class="book"><input type="checkbox" name="book"' + checked(bookOk && book.use) + (bookOk ? '' : ' disabled') + '> ' + t('useBook') + '</label>' +
      '<label class="book"><input type="checkbox" name="random"' + checked(bookOk && book.random) + (bookOk && book.use ? '' : ' disabled') + '> ' + t('randomBook') + '</label>' +
      '<button type="button" class="button new-game">' + t('play') + '</button>' +
      '</div>' +
      '<div class="local-play__status"></div>' +
      '<div class="local-play__after"></div>' +
      '</section>';
  }

  // New game reloads the page with the new settings: the round page cannot be started again in place
  $(document).on('click', '.local-play button.new-game', function() {
    var $p = $(this).closest('.local-play'),
      key = $p.find('select[name=variant]').val(),
      colour = $p.find('select[name=colour]').val(),
      depth = $p.find('select[name=depth]').val(),
      seconds = $p.find('select[name=seconds]').val(),
      useBook = $p.find('input[name=book]').is(':checked') ? 1 : 0,
      random = $p.find('input[name=random]').is(':checked') ? 1 : 0;
    if (colour === 'random') colour = Math.random() < 0.5 ? 'white' : 'black';
    location.search = '?variant=' + encodeURIComponent(key) + '&colour=' + colour + '&depth=' + depth +
      '&seconds=' + seconds + '&book=' + useBook + '&random=' + random;
  });

  // Links of the round page: the analysis board opens the game as a PDN (analysis board: #pdn=); the other
  // server links have no place on the local site and are left alone.
  document.addEventListener('click', function(e) {
    var a = e.target && e.target.closest ? e.target.closest('a[href]') : null;
    if (!a) return;
    var href = a.getAttribute('href') || '';
    if (href.indexOf('/local') === 0) {
      e.preventDefault();
      e.stopPropagation();
      openAnalysis();
    }
  }, true);

  // After a game the analysis board is the next step: the game as a PDN, opened at its last move, where
  // "Request a computer analysis" gives rún's evaluation of every position.
  function showAfterGame() {
    var box = $('.local-play__after');
    if (!box.length) return;
    box.empty().append(
      $('<a class="button button-empty text local-analysis">').attr('href', '#').attr('data-icon', 'A')
        .text(t('analysisBoard')).on('click', function(e) { e.preventDefault(); openAnalysis(); })
    );
  }

  function pdnText() {
    var g = game, moves = '', i;
    for (i = 0; i < g.sans.length; i++) {
      if (i % 2 === 0) moves += (i / 2 + 1) + '. ';
      moves += g.sans[i] + (i + 1 < g.sans.length ? ' ' : '');
    }
    var white = g.human === 'white' ? t('you') : 'rún', black = g.human === 'black' ? t('you') : 'rún';
    var date = new Date(), day = date.getFullYear() + '.' + pad(date.getMonth() + 1) + '.' + pad(date.getDate());
    return [
      '[Event "' + t('localGame') + '"]',
      '[Site "lidraughts.local"]',
      '[Date "' + day + '"]',
      '[White "' + white + '"]',
      '[Black "' + black + '"]',
      '[Result "' + (g.result || '*') + '"]',
      '[GameType "' + g.v.pdnGameType + '"]',
      '',
      moves + (g.result ? ' ' + g.result : '')
    ].join('\n');
  }

  function pad(n) { return (n < 10 ? '0' : '') + n; }

  function openAnalysis() {
    if (!game) return;
    location.href = 'index.html?variant=' + encodeURIComponent(game.v.key) + '#pdn=' + encodeURIComponent(pdnText());
  }

  // ----- start -----

  $(function() {
    var variants = L.start.variants;
    var v = L.start.variant;
    var colour = param('colour') === 'black' ? 'black' : 'white';
    // the page address may carry any depth and time in range (the tests use small ones); the panel's choices are DEPTHS and SECONDS
    var depth = inRange(param('depth'), 1, 20, DEFAULT_DEPTH);
    var seconds = inRange(param('seconds'), 1, 30, DEFAULT_SECONDS);
    book.use = param('book') !== '0';
    book.random = param('random') === '1';

    document.title = t('playAgainstRun') + ' • ' + v.name;
    $('main.round .round__side').append(panelHtml(variants, v, colour, depth, seconds));

    // ?fen= starts from a position of the variant (checked by start.js); the game is played from there
    var fen = (L.start.fen && L.start.variant.key === v.key) ? L.start.fen : v.initialFen;
    var data = roundData(v, fen, colour, depth);
    var engineColour = colour === 'white' ? 'black' : 'white';

    game = {
      v: v,
      human: colour,
      engine: engineColour,
      depth: depth,
      seconds: seconds,
      fen: fen,
      turn: data.game.player,
      sans: [],
      uci: [],
      over: false,
      result: null
    };
    engine = new Engine(v);

    li.socket = { send: socketSend, getVersion: function() { return 0; } };
    round = window.LidraughtsRound.app({
      data: data,
      i18n: L.i18n,
      socketSend: socketSend,
      onChange: function() {},
      element: document.querySelector('main.round .round__app'),
      crosstableEl: document.querySelector('main.round .round__underboard')
    });
    window.localPlayReady = true; // handle for tests

    status(t('yourMove'));
    if (game.turn === engineColour) {
      status(t('thinking', { depth: depth }));
      randomOpening() || computerMove();
    }
  });

  window.lidraughtsLocalPlay = {
    game: function() { return game; },
    pdn: function() { return game ? pdnText() : ''; }
  };
})();
