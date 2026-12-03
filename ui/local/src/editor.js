/*
 * The board editor of the local site (task L3): lidraughts' own editor (lidraughts.editor.js,
 * the bundle the server page loads), started the way editor.scala does, without a server.
 * The variants and the start position come from DraughtsRules and start.js; the links to
 * the analysis board and the URL box are handled in links.js. Plain ES5: it must run from file://.
 */
(function() {
  'use strict';

  var L = window.lidraughtsLocal, R = window.DraughtsRules, $ = window.jQuery;

  $(function() {
    var start = L.start,
      variant = start.variant,
      fen = start.fen || variant.initialFen;

    var variants = start.variants.map(function(v) {
      return { key: v.key, name: v.name, board: v.board, initialFen: v.initialFen };
    });

    // bits.jsData: the 3-part FEN, the colour to move as a letter, the variant list
    window.LidraughtsEditor(document.getElementById('board-editor'), {
      fen: fen.split(':').slice(0, 3).join(':'),
      coords: 2,
      variant: { key: variant.key, name: variant.name, board: variant.board, initialFen: variant.initialFen },
      variants: variants,
      baseUrl: 'editor.html?variant=' + variant.key + '&fen=',
      color: fen.charAt(0) === 'B' ? 'B' : 'W',
      animation: { duration: 300 },
      i18n: L.i18n
    });
    window.localEditorReady = true; // handle for tests
  });
})();
