/*
 * What the analysis board and the board editor start from (task L3). Runs before the page script.
 *
 * The server reads these from the request (UserAnalysis / Editor controllers); here they come from
 * the page address, which works from file://:
 *  - ?variant=<key>       the variant (else the one used last time, else Frisian)
 *  - ?fen=<fen>           a position of that variant, checked with DraughtsRules.normalizeFen
 *  - #pdn=<encoded PDN>   a game: the variant comes from its GameType tag, the moves are replayed
 *                         with anaMove so that every node has the id and uci the tree needs
 * The result is window.lidraughtsLocal.start = {variant, fen, treeParts, pdn, notice}.
 * Plain ES5, no modules: it must run from file://.
 */
(function() {
  'use strict';

  var L = window.lidraughtsLocal = window.lidraughtsLocal || {};
  var R = window.DraughtsRules;
  var t = function(key, args) { return L.t(key, args); };
  var STORAGE = 'lidraughts.local.variant';

  function query() {
    var out = {}, parts = location.search.replace(/^\?/, '').split('&');
    for (var i = 0; i < parts.length; i++) {
      if (!parts[i]) continue;
      var eq = parts[i].indexOf('=');
      var k = decodeURIComponent(eq < 0 ? parts[i] : parts[i].slice(0, eq));
      out[k] = eq < 0 ? '' : decodeURIComponent(parts[i].slice(eq + 1).replace(/\+/g, ' '));
    }
    return out;
  }

  function remembered() {
    try { return window.localStorage.getItem(STORAGE); } catch (e) { return null; }
  }
  function remember(key) {
    try { window.localStorage.setItem(STORAGE, key); } catch (e) { /* private window, file:// settings */ }
  }

  function captureLength(dests) {
    var m = /^#(\d+) /.exec(dests || '');
    return m ? parseInt(m[1], 10) : 0;
  }

  // the root of a tree: its ply gives the side to move (the server takes it from the FEN's turns)
  function rootPart(variant, fen) {
    return {
      ply: R.ply(variant.key, fen),
      fen: fen,
      captLen: captureLength(R.dests(variant.key, fen, '').dests)
    };
  }

  // importPdn gives every move with its orig and dest fields. The uci is those fields written one
  // after another, so a longer uci is a whole multi-capture: anaMove takes it with fullCapture.
  function replayPdn(variant, fen, moves, notices) {
    var treeParts = [rootPart(variant, fen)];
    var path = '', current = fen;
    for (var i = 0; i < moves.length; i++) {
      var m = moves[i];
      var resp = R.anaMove({
        variant: variant.key,
        fen: current,
        path: path,
        orig: m.orig,
        dest: m.dest,
        uci: m.uci,
        fullCapture: m.uci.length > m.orig.length + m.dest.length
      });
      if (resp.t !== 'node') {
        notices.push(t('pdnIllegalMove', { move: m.san || m.uci, error: String(resp.d) }));
        break;
      }
      treeParts.push(resp.d.node);
      path += resp.d.node.id;
      current = resp.d.node.fen;
    }
    return treeParts;
  }

  function visibleVariants() {
    return R.variants().filter(function(v) { return v.visible; });
  }

  function findVariant(variants, key) {
    for (var i = 0; i < variants.length; i++) if (variants[i].key === key) return variants[i];
    return null;
  }

  function start() {
    var visible = visibleVariants(), params = query(), notices = [];
    var variant = findVariant(visible, params.variant) || findVariant(visible, remembered()) || visible[0];
    var fen = null, pdn = null, treeParts = null, pdnMatch = /^#pdn=(.*)$/.exec(location.hash);

    if (pdnMatch) {
      var text = decodeURIComponent(pdnMatch[1]);
      var imported = R.importPdn(text);
      if (!imported.variant) {
        notices.push(t('pdnNotRead', { error: imported.error || '' }));
      } else {
        var pdnVariant = findVariant(visible, imported.variant);
        if (!pdnVariant) notices.push(t('pdnUnsupported', { variant: imported.variant }));
        else {
          variant = pdnVariant;
          fen = imported.fen;
          pdn = text;
          treeParts = replayPdn(variant, fen, imported.moves || [], notices);
          if (imported.error) notices.push(t('pdnStopped', { error: imported.error }));
        }
      }
    } else if (params.fen) {
      var normalized = R.normalizeFen(variant.key, params.fen);
      if (normalized) fen = normalized;
      else notices.push(t('fenInvalid', { variant: variant.name, fen: params.fen }));
    }

    if (!treeParts) treeParts = [rootPart(variant, fen || variant.initialFen)];
    remember(variant.key);
    L.variantKey = variant.key;
    L.start = {
      variant: variant,
      variants: visible,
      fen: fen,
      pdn: pdn,
      treeParts: treeParts,
      notice: notices.join(' ') || null
    };
  }

  start();
})();
