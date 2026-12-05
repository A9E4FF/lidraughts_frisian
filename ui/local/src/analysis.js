/*
 * Post-game analysis of the local site (task "post-game analysis" in the local-site roadmap).
 *
 * The analysis board asks the server for computer analysis with socket.send('requestAnalysis').
 * On the local site that message is answered here instead: rún (ui/ceval, the same engine as the
 * live evaluation) looks at every position of the mainline in turn, and the board gets what the
 * server would send: a centipawn evaluation per node (node.eval, white's point of view) and an
 * analysis summary per colour (average centipawn loss and inaccuracy, mistake and blunder counts,
 * as in ui/analyse/src/interfaces.ts). The board's own chart and move annotations then show them.
 *
 * Plain ES5, loaded before local.js. Exposes window.lidraughts.localGameAnalysis(ctrl).
 *
 * Thresholds for inaccuracy, mistake and blunder are winning-chance losses of 10, 20 and 30 points
 * (the same win% bands lidraughts uses), taken from ceval's winningChances.povDiff.
 */
(function() {
  'use strict';

  var li = window.lidraughts;
  var DEPTH = 6;               // rún search depth for each position
  var WAIT_MS = 60000;         // give up on a position after this long
  var POLL_MS = 150;
  var running = false;
  var patternSeries = null;    // Frisian 10 x 10 only: [{ply, total, control}] of the last analysis, else null

  // cp of an evaluation from white's point of view; mates and wins count as a large score
  function cpOf(ev) {
    if (!ev) return 0;
    if (typeof ev.cp === 'number') return ev.cp;
    if (typeof ev.win === 'number') return ev.win > 0 ? 1000 : -1000;
    return 0;
  }

  // loss of the mover in winning chances, on the scale where 1 is 100 win points (same curve as
  // ceval's winningChances.ts: 2 / (1 + exp(-0.004 cp)) - 1, halved to a win% fraction)
  function winLoss(color, before, after) {
    var wc = function(cp) { return 2 / (1 + Math.exp(-0.004 * cp)) - 1; };
    var pov = color === 'white' ? 1 : -1;
    var diff = (wc(cpOf(after)) - wc(cpOf(before))) * pov / 2;
    return Math.max(0, -diff);
  }

  function emptySide() {
    return { acpl: 0, inaccuracy: 0, mistake: 0, blunder: 0, moves: 0, cplSum: 0 };
  }

  function finishSide(s) {
    return {
      acpl: s.moves ? Math.round(s.cplSum / s.moves) : 0,
      inaccuracy: s.inaccuracy,
      mistake: s.mistake,
      blunder: s.blunder
    };
  }

  // the mainline nodes from the root to the last ply, with the ply each one sits at
  function mainlinePlies(ctrl) {
    var out = [];
    var last = ctrl.tree.lastPly();
    for (var p = ctrl.tree.root.ply; p <= last; p++) out.push(p);
    return out;
  }

  // waits until the position on the board has an evaluation at DEPTH (or WAIT_MS passes)
  function evalPosition(ctrl) {
    return new Promise(function(resolve) {
      var started = Date.now();
      (function poll() {
        var node = ctrl.node;
        var ev = node && node.ceval;
        if (ev && ev.depth >= DEPTH) return resolve(ev);
        if (Date.now() - started > WAIT_MS) return resolve(ev || null);
        setTimeout(poll, POLL_MS);
      })();
    });
  }

  function run(ctrl, redraw) {
    if (running) return Promise.resolve(false);
    running = true;
    var origPath = ctrl.path;
    var plies = mainlinePlies(ctrl);
    var nodes = {};      // ply -> node
    var evals = {};      // ply -> eval
    var terms = {};      // ply -> { total, control } of rún's pattern terms (Frisian 10 x 10 only)
    patternSeries = null;

    if (!ctrl.ceval.enabled()) ctrl.toggleCeval();

    // one position after another: jump to it, wait for rún's evaluation, store it on the node
    var chain = Promise.resolve();
    plies.forEach(function(ply) {
      chain = chain.then(function() {
        ctrl.userJump(ctrl.mainlinePathToPly(ply));
        return evalPosition(ctrl).then(function(ev) {
          if (ev) {
            evals[ply] = { cp: cpOf(ev), depth: ev.depth };
            nodes[ply] = ctrl.node;
            ctrl.node.eval = evals[ply];
          }
          return termsAt(ctrl.node.fen).then(function(t) { if (t) terms[ply] = t; });
        });
      });
    });

    return chain.then(function() {
      // summary per colour; ply 1 is white's first move, and a move's colour is the colour of the node
      var sides = { white: emptySide(), black: emptySide() };
      for (var i = 1; i < plies.length; i++) {
        var before = evals[plies[i - 1]], after = evals[plies[i]];
        if (!before || !after) continue;
        var node = nodes[plies[i]];
        var color = node.ply % 2 === 1 ? 'white' : 'black'; // the mover of a node is the side that moved into it
        var cpl = Math.max(0, (color === 'white' ? cpOf(before) - cpOf(after) : cpOf(after) - cpOf(before)));
        var loss = winLoss(color, before, after);
        var s = sides[color];
        s.moves++;
        s.cplSum += cpl;
        if (loss >= 0.3) s.blunder++;
        else if (loss >= 0.2) s.mistake++;
        else if (loss >= 0.1) s.inaccuracy++;
      }
      var series = plies.filter(function(p) { return terms[p]; }).map(function(p) {
        return { ply: p, total: terms[p].total, control: terms[p].control };
      });
      patternSeries = series.length ? series : null;
      ctrl.data.analysis = {
        id: 'local',
        white: finishSide(sides.white),
        black: finishSide(sides.black),
        partial: false
      };
      // the chart's division lines read game.division (empty: no opening or endgame marks on the local site)
      if (!ctrl.data.game.division) ctrl.data.game.division = {};
      li.pubsub.emit('analysis.server.progress', { game: ctrl.data.game, analysis: ctrl.data.analysis, treeParts: plies.map(function(p) { return nodes[p]; }).filter(Boolean) });
      ctrl.userJump(origPath);
      if (redraw) redraw();
      running = false;
      return true;
    }).catch(function(err) {
      running = false;
      console.log('Local game analysis stopped: ' + (err && err.message ? err.message : err));
      return false;
    });
  }

  // rún's pattern terms of a position (ui/ceval's "Pattern Eval Score" numbers): the total in men from White's point of
  // view, and White's share of the board control, 0 to 1 (as ui/ceval view.ts boardControl). Null outside Frisian 10 x 10.
  function termsAt(fen) {
    var R = window.RunEngine;
    if (!R || !R.evalTerms) return Promise.resolve(null);
    return R.evalTerms('frisian', fen).then(function(r) {
      return r ? { total: r.total, control: boardControl(r.control) } : null;
    }, function() { return null; });
  }

  function boardControl(control) {
    var white = 0, all = 0;
    for (var i = 0; i < control.length; i++) {
      if (control[i] > 0) white += control[i];
      all += Math.abs(control[i]);
    }
    return all > 0 ? white / all : 0.5;
  }

  li.localGameAnalysis = function(ctrl, redraw) {
    return run(ctrl, redraw);
  };

  // The request control and chart are lidraughts' own: the "Computer analysis" panel of the game page's
  // underboard (app/views/analyse/replay.scala: div.computer-analysis with form.future-game-analysis, replaced
  // by the advantage chart #acpl-chart once there is an analysis; chart/acpl.js with Highcharts, loaded from
  // assets/ as on the server) and its CSS (analyse.local: _computer-analysis.scss). The side panel here holds
  // it; the server's underboard (serverSideUnderboard.ts) is not used, because it replaces the board's FEN and
  // PDN boxes. The summary per colour and "Learn from your mistakes" are the board's own (ui/analyse acpl.ts).
  var FORM_HTML = '<form class="future-game-analysis">' +
    '<button type="submit" class="button text"><span class="is3 text" data-icon="\ue004">Request a computer analysis</span></button>' +
    '</form>';

  li.localGameAnalysisPanel = {
    mount: function(side, analyse) {
      var $ = window.jQuery;
      var analysedPlies = null; // length of the mainline when the chart was drawn
      var $box = $('<section class="local-analysis analyse__underboard">' +
        '<div class="analyse__underboard__panels"><div class="computer-analysis active">' + FORM_HTML + '</div></div>' +
      '</section>');
      var $panel = $box.find('.computer-analysis');
      side.append($box);

      function showForm() {
        analysedPlies = null;
        $panel.html(FORM_HTML);
      }

      // the chart only shows the analysed game: moves added afterwards bring the request button back
      li.pubsub.on('analysis.change', function() {
        if (analysedPlies === null || running) return;
        if (analyse.ctrl().tree.lastPly() !== analysedPlies) showForm();
      });

      $panel.on('submit', 'form', function() {
        var $btn = $panel.find('button').prop('disabled', true);
        run(analyse.ctrl(), analyse.redraw).then(function(ok) {
          if (!ok) return $btn.prop('disabled', false);
          analysedPlies = analyse.ctrl().tree.lastPly();
          $panel.html('<div id="acpl-chart"></div>' + (patternSeries ? '<div id="pattern-total-chart" class="pattern-chart"></div><div id="pattern-control-chart" class="pattern-chart"></div>' : ''));
          drawChart(analyse);
          if (patternSeries) drawPatternCharts(patternSeries);
        });
        return false;
      });
    }
  };

  // Frisian 10 x 10: the total score per move (men, White's point of view) and White's board control (0 to 1), one graph each,
  // drawn with the Highcharts of lidraughts' own charts (chart/common.js, as the advantage chart uses)
  function drawPatternCharts(series) {
    var total = [], control = [];
    series.forEach(function(s) {
      total.push([s.ply, s.total]);
      control.push([s.ply, s.control]);
    });
    li.loadScript('javascripts/chart/common.js').then(function() {
      return li.chartCommon('highchart');
    }).then(function() {
      patternLine('pattern-total-chart', 'Total score (men, White +)', total, { plotAt: 0, color: '#2f7ed8' });
      patternLine('pattern-control-chart', 'White controls the board (0 to 1)', control, { min: 0, max: 1, plotAt: 0.5, color: '#c4572b' });
    });
  }

  function patternLine(id, title, points, opts) {
    var el = document.getElementById(id);
    if (!el || !window.jQuery) return;
    window.jQuery(el).highcharts({
      chart: { height: 160, backgroundColor: 'transparent', animation: false },
      title: { text: title, style: { fontSize: '13px' } },
      credits: { enabled: false },
      legend: { enabled: false },
      xAxis: { title: { text: 'Ply' }, min: points.length ? points[0][0] : 0, max: points.length ? points[points.length - 1][0] : 0 },
      yAxis: { title: { text: null }, min: opts.min, max: opts.max, plotLines: [{ value: opts.plotAt, width: 1, color: '#ccc' }] },
      series: [{ data: points, color: opts.color, lineWidth: 1.5, marker: { enabled: false }, animation: false }],
      tooltip: { valueDecimals: 2 }
    });
  }

  // lidraughts' advantage chart, as the game page draws it
  function drawChart(analyse) {
    var ctrl = analyse.ctrl();
    li.loadScript('javascripts/chart/acpl.js').then(function() {
      var el = document.getElementById('acpl-chart');
      if (el) li.advantageChart(ctrl.getChartData(), ctrl.trans, el);
    });
  }

})();
