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
      ctrl.data.analysis = {
        id: 'local',
        white: finishSide(sides.white),
        black: finishSide(sides.black),
        partial: false
      };
      if (li.advantageChart) li.advantageChart.update(ctrl.getChartData());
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

  li.localGameAnalysis = function(ctrl, redraw) {
    return run(ctrl, redraw);
  };

  // the evaluation graph under the side panel: white's winning chances at each mainline ply, as an
  // inline SVG (lidraughts' own chart needs Highcharts and its loaders; this page keeps to plain SVG).
  // A click on the graph jumps to that ply.
  function drawChart(ctrl) {
    var el = document.getElementById('local-acpl-chart');
    if (!el) return;
    var pts = [], n = ctrl.tree.root;
    pts.push(n.eval ? n.eval.cp : 0);
    while (n.children && n.children[0]) {
      n = n.children[0];
      pts.push(n.eval ? n.eval.cp : (pts[pts.length - 1] || 0));
    }
    var W = 400, H = 120;
    var wc = function(cp) { return 2 / (1 + Math.exp(-0.004 * cp)) - 1; };
    var xs = function(i) { return pts.length < 2 ? 0 : i * W / (pts.length - 1); };
    var ys = function(cp) { return H / 2 - wc(cp) * H / 2; };
    var d = pts.map(function(cp, i) { return (i ? 'L' : 'M') + xs(i).toFixed(1) + ',' + ys(cp).toFixed(1); }).join(' ');
    var svgNS = 'http://www.w3.org/2000/svg';
    el.innerHTML = '';
    var svg = document.createElementNS(svgNS, 'svg');
    svg.setAttribute('viewBox', '0 0 ' + W + ' ' + H);
    svg.setAttribute('preserveAspectRatio', 'none');
    svg.setAttribute('width', '100%');
    svg.setAttribute('height', H);
    svg.style.cssText = 'display:block;background:#fff;border:1px solid #dcdcdc;cursor:pointer';
    var mid = document.createElementNS(svgNS, 'line');
    mid.setAttribute('x1', 0); mid.setAttribute('x2', W); mid.setAttribute('y1', H / 2); mid.setAttribute('y2', H / 2);
    mid.setAttribute('stroke', '#bbb');
    svg.appendChild(mid);
    var line = document.createElementNS(svgNS, 'path');
    line.setAttribute('d', d);
    line.setAttribute('fill', 'none');
    line.setAttribute('stroke', '#3f8f4f');
    line.setAttribute('stroke-width', '2');
    line.setAttribute('vector-effect', 'non-scaling-stroke');
    svg.appendChild(line);
    svg.addEventListener('click', function(e) {
      var r = svg.getBoundingClientRect();
      var i = Math.round((e.clientX - r.left) / r.width * (pts.length - 1));
      var plies = mainlinePlies(ctrl);
      if (i >= 0 && i < plies.length) ctrl.userJump(ctrl.mainlinePathToPly(plies[i]));
    });
    el.appendChild(svg);
  }

  // side panel: "Computer analysis" button and the chart (mounted by local.js at boot)
  li.localGameAnalysisPanel = {
    mount: function(side, analyse) {
      var box = document.createElement('div');
      box.className = 'local-analysis';
      box.style.cssText = 'margin-top:12px';
      var btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'button';
      btn.textContent = 'Computer analysis';
      var status = document.createElement('p');
      status.style.cssText = 'margin:6px 0 0;font-size:12px;color:#7a7a7a;min-height:1.2em';
      var chart = document.createElement('div');
      chart.id = 'local-acpl-chart';
      chart.style.cssText = 'margin-top:8px';
      box.appendChild(btn);
      box.appendChild(status);
      box.appendChild(chart);
      side.append(box);
      btn.onclick = function() {
        if (running) return;
        status.textContent = 'Analysing the game with rún: depth ' + DEPTH + ', one position at a time...';
        btn.disabled = true;
        run(analyse.ctrl(), analyse.redraw).then(function(ok) {
          btn.disabled = false;
          status.textContent = ok ? 'Done. Average centipawn loss and move marks are on the moves.' : 'The analysis stopped; try again.';
          if (ok) drawChart(analyse.ctrl());
        });
      };
    }
  };
})();
