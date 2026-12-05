/*
 * Pattern list of the Frisian 10 x 10 evaluation (patterns.html). Reads the patterns of rún's 10 x 10 network through
 * RunEngine.evalPatterns (the Hub command "patterns", engine/run/src/terms.cpp) and lists them: the 9 windows with their
 * squares, the 3^8 patterns of one window at a time, and the king patterns. Plain ES5, loaded after run-engine.js.
 */
(function() {
  'use strict';

  var PAGE = 300;
  var data = null;     // { windows: [{squares, values}], kings: [100], bias }
  var order = [];      // pattern indices of the window shown, in the order of the sort
  var shown = 0;

  // dense square d (0..49, row by row from the top; square 0 is b10, as in ui/ceval): name
  function squareName(d) {
    var row = Math.floor(d / 5), rank = 10 - row;
    var cols = rank % 2 === 0 ? [1, 3, 5, 7, 9] : [0, 2, 4, 6, 8];
    return 'abcdefghij'.charAt(cols[d % 5]) + rank;
  }

  function signed(v) {
    return (v > 0 ? '+' : '') + v.toFixed(3);
  }

  function setStatus(text) {
    document.getElementById('pattern-status').textContent = text;
  }

  // squares of the own and the opponent men of pattern c of window w (digit k of c: 0 empty, 1 own, 2 opponent)
  function digits(c) {
    var out = [];
    for (var k = 0; k < 8; k++) {
      out.push(c % 3);
      c = Math.floor(c / 3);
    }
    return out;
  }

  function patternCells(w, c) {
    var sq = data.windows[w].squares, dg = digits(c), own = [], opp = [];
    for (var k = 0; k < 8; k++) {
      if (dg[k] === 1) own.push(squareName(sq[k]));
      else if (dg[k] === 2) opp.push(squareName(sq[k]));
    }
    return { own: own.join(' ') || '-', opp: opp.join(' ') || '-' };
  }

  function renderSummary() {
    var rows = '';
    for (var w = 0; w < data.windows.length; w++) {
      rows += '<tr><td>' + (w + 1) + '</td><td>' + data.windows[w].squares.map(squareName).join(' ') +
        '</td><td class="num">' + data.windows[w].values.length + '</td></tr>';
    }
    document.getElementById('window-rows').innerHTML = rows;
    document.getElementById('bias-line').textContent = 'Bias of the output: ' + signed(data.bias) +
      ' men. Every window pattern and king pattern is added to the sum of the vectors before the clip.';
    document.getElementById('pattern-summary').hidden = false;
  }

  function renderKings() {
    var rows = '';
    for (var d = 0; d < 50; d++) {
      rows += '<tr><td>' + squareName(d) + '</td><td class="num own">' + signed(data.kings[d]) +
        '</td><td class="num opp">' + signed(data.kings[d + 50]) + '</td></tr>';
    }
    document.getElementById('king-rows').innerHTML = rows;
    document.getElementById('king-section').hidden = false;
  }

  function sortWindow() {
    var values = data.windows[+document.getElementById('window-pick').value].values;
    var pick = document.getElementById('sort-pick').value;
    order = values.map(function(v, c) { return c; });
    if (pick === 'desc') order.sort(function(a, b) { return values[b] - values[a] || a - b; });
    else if (pick === 'asc') order.sort(function(a, b) { return values[a] - values[b] || a - b; });
    shown = 0;
    document.getElementById('pattern-rows').innerHTML = '';
    showMore();
  }

  function showMore() {
    var w = +document.getElementById('window-pick').value;
    var values = data.windows[w].values, rows = '';
    var end = Math.min(order.length, shown + PAGE);
    for (var i = shown; i < end; i++) {
      var c = order[i], cells = patternCells(w, c);
      rows += '<tr><td>' + c + '</td><td class="own">' + cells.own + '</td><td class="opp">' + cells.opp +
        '</td><td class="num">' + signed(values[c]) + '</td></tr>';
    }
    shown = end;
    document.getElementById('pattern-rows').insertAdjacentHTML('beforeend', rows);
    document.getElementById('more-rows').hidden = shown >= order.length;
    document.getElementById('window-count').textContent = 'Showing ' + shown + ' of ' + order.length + ' patterns.';
  }

  function renderWindowSection() {
    var pick = document.getElementById('window-pick');
    var opts = '';
    for (var w = 0; w < data.windows.length; w++) opts += '<option value="' + w + '">Window ' + (w + 1) + '</option>';
    pick.innerHTML = opts;
    pick.addEventListener('change', sortWindow);
    document.getElementById('sort-pick').addEventListener('change', sortWindow);
    document.getElementById('more-rows').addEventListener('click', showMore);
    document.getElementById('window-section').hidden = false;
    sortWindow();
  }

  function start() {
    if (!window.RunEngine || !window.RunEngine.evalPatterns) {
      setStatus('rún could not be loaded in this browser, so the patterns cannot be listed.');
      return;
    }
    window.RunEngine.evalPatterns('frisian').then(function(r) {
      if (!r) {
        setStatus('The patterns of the 10 x 10 network could not be read.');
        return;
      }
      data = r;
      setStatus('');
      renderSummary();
      renderKings();
      renderWindowSection();
    });
  }

  start();
})();
