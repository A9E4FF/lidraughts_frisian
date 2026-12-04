/*
 * Adapters for the server pages that the analysis board and the editor link to (task L3).
 * ui/analyse and ui/editor are unchanged: their links and forms are rewritten or hidden here.
 *  - links to /editor and /analysis/... open the local pages with the same variant and FEN,
 *  - the FEN box and the PDN "import" button of the analysis board reload the page with the new
 *    position or game (?variant=&fen= or #pdn=), since the server would navigate there,
 *  - server-only entries (study, continue from here, play against the machine or a friend, puzzle
 *    editor, the editor's URL box) are hidden,
 *  - the analysis board gets "Open PDN file" and "Download PDN" in its side panel.
 * Plain ES5, no modules: it must run from file://.
 */
(function() {
  'use strict';

  var L = window.lidraughtsLocal;
  var t = function(key, args) { return L.t(key, args); };
  var $ = window.jQuery;
  var isEditor = !!document.getElementById('board-editor');

  // ----- the page for a state -----

  function build(params) {
    var parts = [];
    for (var k in params) if (params[k] !== null && params[k] !== undefined && params[k] !== '')
      parts.push(encodeURIComponent(k) + '=' + encodeURIComponent(params[k]));
    return parts.join('&');
  }

  function pageUrl(page, params, hash) {
    return page + '?' + build(params) + (hash || '');
  }

  function currentVariant() {
    return L.variantKey;
  }

  function currentPage() {
    return isEditor ? 'editor.html' : 'index.html';
  }

  // "/editor?fen=..&variant=.." and "/analysis/[puzzle/][variant/]FEN" as the server pages write them
  function localTarget(href) {
    var m, params;
    if ((m = /^\/editor\?(.*)$/.exec(href))) {
      params = {};
      m[1].split('&').forEach(function(kv) {
        var i = kv.indexOf('=');
        if (i > 0) params[decodeURIComponent(kv.slice(0, i))] = decodeURIComponent(kv.slice(i + 1));
      });
      return pageUrl('editor.html', { variant: params.variant || currentVariant(), fen: params.fen || '' });
    }
    if ((m = /^\/analysis\/(?:puzzle\/)?(?:([a-z0-9]+)\/)?(.+)$/.exec(href))) {
      var fen = decodeURIComponent(m[2].replace(/_/g, ' '));
      return pageUrl('index.html', { variant: m[1] || currentVariant(), fen: fen });
    }
    return null;
  }

  // A new address on the same page with only the hash changed does not reload the page, and the
  // start state (start.js) is read at load: so such a change is followed by a reload.
  function go(url) {
    var here = window.location.href.split('#')[0],
      there = new URL(url, window.location.href).href.split('#')[0];
    window.location.href = url;
    if (here === there) window.location.reload();
  }

  // ----- server-only parts, hidden -----

  var css = [
    // analysis board: study, puzzle editor, continue from here, play against the machine or a friend
    '.action-menu form[action], .action-menu .continue-with, .action-menu [data-icon="U"], .action-menu [data-icon="-"] { display: none !important; }',
    // board editor: study, continue from here, play against the machine or a friend, URL box
    '.board-editor form[action], .board-editor .continue-with, .board-editor a:has(> [data-icon="U"]), .board-editor .copyables p:nth-child(2) { display: none !important; }',
    '.local-notice { margin: 0 0 12px; padding: 8px 12px; background: #fff3cd; color: #333; font-size: 14px; max-width: 600px; }',
    '.local-tools { margin-top: 16px; }',
    '.local-tools .button { display: block; margin-bottom: 8px; cursor: pointer; }',
    '.local-tools input[type=file] { display: none; }'
  ].join('\n');
  var style = document.createElement('style');
  style.textContent = css;
  document.head.appendChild(style);

  // ----- clicks on server links, the FEN box, the PDN import button -----

  document.addEventListener('click', function(e) {
    var a = e.target && e.target.closest ? e.target.closest('a[href]') : null;
    if (a) {
      var target = localTarget(a.getAttribute('href'));
      if (target) {
        e.preventDefault();
        e.stopPropagation();
        go(target);
        return;
      }
    }
    if (e.target && e.target.closest && e.target.closest('.local-download')) {
      e.preventDefault();
      downloadPdn();
      return;
    }
    var importButton = e.target && e.target.closest ? e.target.closest('.copyables .pdn button') : null;
    if (importButton) {
      var text = document.querySelector('.copyables .pdn textarea');
      e.preventDefault();
      e.stopPropagation();
      go(pageUrl(currentPage(), { variant: currentVariant() }, '#pdn=' + encodeURIComponent(text ? text.value : '')));
    }
  }, true);

  document.addEventListener('change', function(e) {
    var input = e.target;
    if (!input || input.tagName !== 'INPUT') return;
    var isFen = input.classList.contains('analyse__underboard__fen') ||
      (isEditor && input.classList.contains('copyable') && !input.hasAttribute('readonly'));
    if (!isFen) return;
    e.stopPropagation();
    go(pageUrl(currentPage(), { variant: currentVariant(), fen: input.value }));
  }, true);

  // ----- notices -----

  function notice(message) {
    var header = document.getElementById('top');
    if (!header || !message) return;
    var div = document.createElement('div');
    div.className = 'local-notice';
    div.textContent = message;
    header.parentNode.insertBefore(div, header.nextSibling);
  }

  // ----- analysis board: open and download a PDN -----

  function readPdnFile(file) {
    var reader = new FileReader();
    reader.onload = function() {
      go(pageUrl(currentPage(), { variant: currentVariant() }, '#pdn=' + encodeURIComponent(String(reader.result))));
    };
    reader.readAsText(file);
  }

  function downloadPdn() {
    var text = document.querySelector('.copyables .pdn textarea');
    var blob = new Blob([text ? text.value : ''], { type: 'application/x-chess-pgn' });
    var url = URL.createObjectURL(blob);
    var a = document.createElement('a');
    a.href = url;
    a.download = 'lidraughts-' + currentVariant() + '.pdn';
    document.body.appendChild(a);
    a.click();
    setTimeout(function() {
      URL.revokeObjectURL(url);
      a.remove();
    }, 1000);
  }

  // The side panel is cloned by the analysis board at boot, which drops jQuery handlers: so the
  // controls are handled by delegation on the document (see the listeners below).
  function analysisTools() {
    var side = document.querySelector('main.analyse .analyse__side');
    if (!side || !$) return;
    var input = $('<input type="file" class="local-open" accept=".pdn,.txt,text/plain">');
    var label = $('<label class="button button-empty text">').attr('data-icon', 'G').text(t('openPdnFile')).append(input);
    var download = $('<a class="button button-empty text local-download">').attr('data-icon', 'x').text(t('downloadPdn'));
    var play = $('<a class="button button-empty text">').attr('href', 'play.html?variant=' + currentVariant()).text(t('playAgainstRun'));
    $(side).append($('<div class="local-tools">').append(label, download, play));
  }

  document.addEventListener('change', function(e) {
    var input = e.target;
    if (input && input.classList && input.classList.contains('local-open') && input.files && input.files[0])
      readPdnFile(input.files[0]);
  }, true);

  $(function() {
    notice(L.start && L.start.notice);
    if (!isEditor) analysisTools();
  });
})();
