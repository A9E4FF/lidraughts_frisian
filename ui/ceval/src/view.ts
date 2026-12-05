import { Eval, CevalCtrl, ParentCtrl, NodeEvals } from './types';
import * as winningChances from './winningChances';
import { defined } from 'common';
import { renderEval } from 'draughts';
import pv2san from './pv2san';
import { h } from 'snabbdom';
import { VNode } from 'snabbdom/vnode';
import { scan2uci } from './main';

let gaugeLast = 0;
const gaugeTicks: VNode[] = [...Array(8).keys()].map(i =>
  h(i === 3 ? 'tick.zero' : 'tick', { attrs: { style: `height: ${(i + 1) * 12.5}%` } })
);

function localEvalInfo(ctrl: ParentCtrl, evs: NodeEvals): Array<VNode | string> {
  const ceval = ctrl.getCeval(), trans = ctrl.trans;
  if (!evs.client) return [
    evs.server && ctrl.nextNodeBest() ? trans.noarg('usingServerAnalysis') : trans.noarg('loadingEngine'),
  ];

  const t: Array<VNode | string> = evs.client.cloud ? [
    trans('depthX', evs.client.depth || 0),
    h('span.cloud', { attrs: { title: trans.noarg('cloudAnalysis') } }, 'Cloud')
  ] : [
    trans('depthX', (evs.client.depth || 0) + '/' + evs.client.maxDepth)
  ];
  if (ceval.canGoDeeper()) t.push(h('a.deeper', {
    attrs: {
      title: trans.noarg('goDeeper'),
      'data-icon': 'O'
    },
    hook: {
      insert: vnode => (vnode.elm as HTMLElement).addEventListener('click', () => {
        ceval.goDeeper();
        ceval.redraw();
      })
    }
  }));
  else if (!evs.client.cloud && evs.client.knps) t.push(', ' + Math.round(evs.client.knps) + ' knodes/s');
  return t;
}

function threatInfo(ctrl: ParentCtrl, threat?: Tree.ClientEval | false): string {
  if (!threat) return ctrl.trans.noarg('loadingEngine');
  let t = ctrl.trans('depthX', (threat.depth || 0) + '/' + threat.maxDepth);
  if (threat.knps) t += ', ' + Math.round(threat.knps) + ' knodes/s';
  return t;
}

// local site, Frisian 8x8 (rún with the endgame databases, engine/run/egdb): the exact value of a position with at
// most 4 pieces, from RunEngine.probe(); fetched once per position, then the board is redrawn
const egdbCache: { [fen: string]: string | undefined } = {}; // '' when the database has no value
function endgameInfo(instance: CevalCtrl, fen: string): VNode | undefined {
  const re = window.RunEngine;
  if (!re || !re.probe || instance.variant.key !== 'frisian8') return;
  const parts = fen.split(':');
  const pieces = parts.slice(1, 3).reduce((n, p) => n + (p.length > 1 ? p.slice(1).split(',').length : 0), 0);
  if (pieces > 4) return;
  if (!(fen in egdbCache)) {
    egdbCache[fen] = undefined;
    re.probe('frisian8', fen).then(r => {
      egdbCache[fen] = r.result === 'win' || r.result === 'loss' ? 'Database: ' + r.result + ' in ' + r.dist + (r.dist === 1 ? ' ply' : ' plies')
        : (r.result === 'draw' ? 'Database: draw' : '');
      instance.redraw();
    });
  }
  const text = egdbCache[fen];
  return text ? h('span.egdb', text) : undefined;
}

// local site, Frisian 10 x 10 (rún's pattern terms, engine/run/src/terms.cpp, RunEngine.evalTerms): a heatmap of which
// side the pattern terms favour on each square, and the sum of the pattern terms. Two switches in the analysis settings
// menu turn them on and off: "Pattern Display" (the heatmap and the terms panel) and "Pattern Eval Score" (the pattern
// sum alone under the engine lines, with White's board control). The terms of a position are fetched once, then the
// board is redrawn.
interface PatternInfo {
  total: number;
  pattern: number;   // the summed-vector term, split below
  windows: number[]; // share of the pattern term of each of the 9 windows (White's point of view, men)
  kings: number;     // share of the king rows
  units: number;     // share of the in-unit biases
  material: number;
  wolf: number;      // king restriction
  promo: number;     // men one or two steps from promotion
  bias: number;
  control: number[]; // the 50 dark squares in dense order: an eighth of each window's share, per window (men)
}
const patternCache: { [fen: string]: PatternInfo | null | undefined } = {}; // null when the engine has no value
const HEATMAP_ID = 'pattern-heatmap';

function patternsSupported(instance: CevalCtrl): boolean {
  return !!window.RunEngine && !!window.RunEngine.evalTerms && instance.variant.key === 'frisian';
}

// the analysis settings switches (ui/analyse actionMenu) use these
export function patternSettingsAvailable(instance: CevalCtrl): boolean {
  return patternsSupported(instance);
}

export function patternDisplayOn(): boolean {
  return window.lidraughts.storage.makeBoolean('frisian.patterns').get();
}

export function patternEvalOn(): boolean {
  return window.lidraughts.storage.makeBoolean('frisian.patternEval').get();
}

export function setPatternDisplay(on: boolean): void {
  window.lidraughts.storage.makeBoolean('frisian.patterns').set(on);
}

export function setPatternEval(on: boolean): void {
  window.lidraughts.storage.makeBoolean('frisian.patternEval').set(on);
}

function patternInfo(instance: CevalCtrl, fen: string): PatternInfo | null | undefined {
  if (!(fen in patternCache)) {
    patternCache[fen] = undefined;
    window.RunEngine!.evalTerms!('frisian', fen).then((r: PatternInfo | null) => {
      patternCache[fen] = r;
      instance.redraw();
    });
  }
  return patternCache[fen];
}

// dense square d (0..49, row by row from the top; square 1 is b10): board row from the top, column from the left
function denseSquare(d: number): { col: number; row: number; name: string } {
  const row = Math.floor(d / 5), rank = 10 - row;
  const cols = rank % 2 === 0 ? [1, 3, 5, 7, 9] : [0, 2, 4, 6, 8];
  const col = cols[d % 5];
  return { col, row, name: 'abcdefghij'.charAt(col) + rank };
}

// the heatmap colours the dark squares themselves: opaque tiles inside cg-board, under the pieces. Blue favours White,
// red favours Black; the colour is blended from the board's own tone by how far the terms favour a side.
const NEUTRAL = [214, 160, 102];
const WHITE_TONE = [29, 78, 216];   // blue
const BLACK_TONE = [185, 28, 28];   // red
// the strongest square of the board is fully coloured, so the colours show contrast within the position
function tileColour(v: number, scale: number): string {
  const tone = v >= 0 ? WHITE_TONE : BLACK_TONE;
  const t = Math.min(1, Math.abs(v) / scale);
  const c = NEUTRAL.map((n, i) => Math.round(n + (tone[i] - n) * t));
  return `rgb(${c[0]},${c[1]},${c[2]})`;
}

function paintHeatmap(ctrl: ParentCtrl, info: PatternInfo | null | undefined): void {
  const board = document.querySelector('.analyse__board.main-board cg-board') as HTMLElement | null;
  if (!board) return;
  let el = board.querySelector('#' + HEATMAP_ID) as HTMLElement | null;
  if (!info) {
    if (el) el.remove();
    return;
  }
  if (!el) {
    el = document.createElement('div');
    el.id = HEATMAP_ID;
    el.style.cssText = 'position:absolute;left:0;top:0;width:100%;height:100%;pointer-events:none;';
    board.insertBefore(el, board.firstChild); // first child: painted under the pieces
  }
  const flip = ctrl.getOrientation() === 'black';
  const scale = Math.max(0.05, ...info.control.map(v => Math.abs(v)));
  el.innerHTML = info.control.map((v, d) => {
    const sq = denseSquare(d);
    const x = flip ? 9 - sq.col : sq.col, y = flip ? 9 - sq.row : sq.row;
    return `<i title="${sq.name}: ${(v > 0 ? '+' : '') + v.toFixed(2)}" style="position:absolute;left:${x * 10}%;top:${y * 10}%;width:10%;height:10%;background:${tileColour(v, scale)};"></i>`;
  }).join('');
}

// the summed terms: a panel in the page below the analysis board (rendered by renderPatternTerms). The king restriction
// is left out here: it is a term of rún's evaluation, but not of the totals shown on the site.
function termRow(name: string, v: number): VNode {
  return h('tr', [h('th', name), h('td', (v > 0 ? '+' : '') + v.toFixed(2))]);
}

function headRow(name: string): VNode {
  return h('tr', [h('th', { attrs: { colspan: 2 } }, name)]);
}

export function renderPatternTerms(instance: CevalCtrl, ctrl: ParentCtrl): VNode | undefined {
  if (!patternsSupported(instance) || !instance.enabled() || !patternDisplayOn()) return undefined;
  const info = patternInfo(instance, ctrl.getNode().fen);
  if (!info) return undefined;
  const total = info.total - info.wolf;
  return h('div.pattern-terms', [
    h('table.slist', [
      headRow("White's board control"),
      h('tr', [h('th', 'Share 0 to 1'), h('td', boardControl(info.control).toFixed(2))]),
      headRow('Pattern term'),
      termRow('Pattern sum', info.pattern),
      headRow('Other terms'),
      termRow('Material', info.material),
      termRow('Men near promotion', info.promo),
      termRow('Bias', info.bias),
      termRow('Total', total)
    ]),
    h('small', "In men, from White's point of view. Blue on the board favours White, red Black."),
    h('p.pattern-links', [h('a', { attrs: { href: 'patterns.html' } }, 'All patterns used by the evaluation')])
  ]);
}

// White's share of the board control: the positive square values over all square values, 0 to 1 (0.5 when the
// position has no square values). 0 = every square favours Black, 0.5 = even, 1 = every square favours White.
export function boardControl(control: number[]): number {
  let white = 0, all = 0;
  for (const v of control) {
    if (v > 0) white += v;
    all += Math.abs(v);
  }
  return all > 0 ? white / all : 0.5;
}

// "Pattern Eval Score": the summed pattern term alone, in men from White's point of view, and White's board control
function patternEvalLine(instance: CevalCtrl, ctrl: ParentCtrl): VNode | undefined {
  if (!patternSettingsAvailable(instance) || !instance.enabled() || !patternEvalOn()) return undefined;
  const info = patternInfo(instance, ctrl.getNode().fen);
  if (!info) return undefined;
  const total = info.total - info.wolf; // the king restriction is left out of the totals
  const sign = total > 0 ? '+' : '';
  return h('div.pattern-eval', {
    attrs: {
      title: 'Total: the evaluation in men from White\'s point of view, without the king restriction. ' +
        'White\'s board control: the positive square values of the heatmap over all square values, from 0 (none) to 1 (all), 0.5 = even.'
    }
  }, [
    h('span.pattern-eval-score', 'Total ' + sign + total.toFixed(2)),
    h('span.pattern-eval-control', ' · White controls ' + boardControl(info.control).toFixed(2))
  ]);
}

// the heatmap of the current position (renderCeval paints it; nothing if off)
function patternPanel(instance: CevalCtrl, ctrl: ParentCtrl): undefined {
  if (!patternsSupported(instance) || !instance.enabled() || !patternDisplayOn()) {
    paintHeatmap(ctrl, null);
    return undefined;
  }
  paintHeatmap(ctrl, patternInfo(instance, ctrl.getNode().fen));
  return undefined;
}

function threatButton(ctrl: ParentCtrl): VNode | null {
  if (ctrl.disableThreatMode && ctrl.disableThreatMode()) return null;
  const node = ctrl.getNode();
  return h('a.show-threat', {
    class: {
      active: ctrl.threatMode(),
      hidden: (node.displayPly !== undefined && node.displayPly !== node.ply)
    },
    attrs: {
      'data-icon': '7',
      title: ctrl.trans.noarg('showThreat') + ' (x)'
    },
    hook: {
      insert: vnode => (vnode.elm as HTMLElement).addEventListener('click', ctrl.toggleThreatMode)
    }
  });
}

function engineName(ctrl: CevalCtrl): VNode[] {
  const version = ctrl.engineName();
  return [
    h('span', version ? {
      attrs: { title: version }
    } : {}, window.lidraughts.engineName),
    ctrl.pnaclSupported ? h('span.native', 'pnacl') : (ctrl.wasmSupported ? h('span.native', 'wasm') : h('span.asmjs', 'asmjs'))
  ];
}

const serverNodes = 5e6;

export function getBestEval(evs: NodeEvals): Eval | undefined {
  const serverEv = evs.server,
    localEv = evs.client;

  if (!serverEv) return localEv;
  if (!localEv) return serverEv;

  // Prefer localEv if it exeeds draughtsnet node limit or finds a better win.
  if (localEv.nodes > serverNodes ||
    (typeof localEv.win !== 'undefined' && (typeof serverEv.win === 'undefined' || Math.abs(localEv.win) < Math.abs(serverEv.win))))
    return localEv;

  return serverEv;
}

export function renderGauge(ctrl: ParentCtrl): VNode | undefined {
  if (ctrl.ongoing || !ctrl.showEvalGauge()) return;
  let ev, bestEv = getBestEval(ctrl.currentEvals());
  if (bestEv) {
    ev = winningChances.povChances('white', bestEv);
    gaugeLast = ev;
  } else ev = gaugeLast;
  return h('div.eval-gauge', {
    class: {
      empty: ev === null,
      reverse: ctrl.getOrientation() === 'black'
    }
  }, [
    h('div.black', { attrs: { style: `height: ${100 - (ev + 1) * 50}%` } }),
    ...gaugeTicks
  ]);
}

export function renderCeval(ctrl: ParentCtrl): VNode | undefined {
  const instance = ctrl.getCeval(), trans = ctrl.trans;
  if (!instance.allowed() || !instance.possible || !ctrl.showComputer()) return;
  const enabled = instance.enabled(),
    evs = ctrl.currentEvals(),
    threatMode = ctrl.threatMode(),
    threat = threatMode && ctrl.getNode().threat,
    bestEv = threat || getBestEval(evs);
  let pearl: VNode | string, percent: number;
  if (bestEv && typeof bestEv.cp !== 'undefined') {
    pearl = renderEval(bestEv.cp);
    percent = evs.client ? Math.min(100, Math.round(100 * evs.client.depth / (evs.client.maxDepth || instance.effectiveMaxDepth()))) : 0;
  } else if (bestEv && defined(bestEv.win)) {
    pearl = '#' + bestEv.win;
    percent = 100;
  } else if (ctrl.gameOver()) {
    pearl = '-';
    percent = 0;
  } else {
    pearl = enabled ? h('i.ddloader') : h('i');
    percent = 0;
  }
  if (threatMode) {
    if (threat) percent = Math.min(100, Math.round(100 * threat.depth / threat.maxDepth));
    else percent = 0;
  }

  const progressBar: VNode | null = enabled ? h('div.bar', h('span', {
    class: { threat: threatMode },
    attrs: { style: `width: ${percent}%` },
    hook: {
      postpatch: (old, vnode) => {
        if (old.data!.percent > percent || !!old.data!.threatMode != threatMode) {
          const el = vnode.elm as HTMLElement;
          const p = el.parentNode as HTMLElement;
          p.removeChild(el);
          p.appendChild(el);
        }
        vnode.data!.percent = percent;
        vnode.data!.threatMode = threatMode;
      }
    }
  })) : null;

  const body: Array<VNode | null> = enabled ? [
    h('pearl', [pearl]),
    h('div.engine', [
      ...(threatMode ? [trans.noarg('showThreat')] : engineName(instance)),
      h('span.info',
        ctrl.gameOver() ? [trans.noarg('gameOver')] :
        (threatMode ? [threatInfo(ctrl, threat)] : localEvalInfo(ctrl, evs))
      ),
      ...(threatMode ? [] : [endgameInfo(instance, ctrl.getNode().fen)])
    ])
  ] : [
    pearl ? h('pearl', [pearl]) : null,
    h('help', [
      ...engineName(instance),
      h('br'),
      trans.noarg('inLocalBrowser')
    ])
  ];

  const switchButton: VNode | null = ctrl.mandatoryCeval && ctrl.mandatoryCeval() ? null : h('div.switch', {
    attrs: { title: trans.noarg('toggleLocalEvaluation') + ' (l)' }
  }, [
    h('input#analyse-toggle-ceval.cmn-toggle.cmn-toggle--subtle', {
      attrs: {
        type: 'checkbox',
        checked: enabled
      },
      hook: {
        insert: vnode => (vnode.elm as HTMLElement).addEventListener('change', ctrl.toggleCeval)
      }
    }),
    h('label', { attrs: { 'for': 'analyse-toggle-ceval' } })
  ])

  return h('div.ceval' + (enabled ? '.enabled' : ''), {
    class: {
      computing: percent < 100 && instance.isComputing()
    }
  }, [
    progressBar,
    ...body,
    threatButton(ctrl),
    patternEvalLine(instance, ctrl),
    patternPanel(instance, ctrl),
    switchButton
  ]);
}

function getElFen(el: HTMLElement): string {
  return el.getAttribute('data-fen')!;
}

function getElUci(e: MouseEvent): string | undefined {
  return $(e.target as HTMLElement).closest('div.pv').attr('data-uci');
}

function checkHover(el: HTMLElement, instance: CevalCtrl): void {
  window.lidraughts.requestIdleCallback(() => {
    instance.setHovering(getElFen(el), $(el).find('div.pv:hover').attr('data-uci'));
  });
}

export function renderPvs(ctrl: ParentCtrl) {
  const instance = ctrl.getCeval();
  if (!instance.allowed() || !instance.possible || !instance.enabled() || ctrl.gameOver() === 'checkmate') return;
  const multiPv = parseInt(instance.multiPv()),
    node = ctrl.getCevalNode();
  let pvs : Tree.PvData[], threat = false;
  if (ctrl.threatMode() && node.threat) {
    pvs = node.threat.pvs;
    threat = true;
  } else if (node.ceval) pvs = node.ceval.pvs;
  else pvs = [];
  return h('div.pv_box', {
    attrs: { 'data-fen': node.fen },
    hook: {
      insert: vnode => {
        const el = vnode.elm as HTMLElement;
        el.addEventListener('mouseover', (e: MouseEvent) => {
          instance.setHovering(getElFen(el), getElUci(e));
        });
        el.addEventListener('mouseout', () => {
          instance.setHovering(getElFen(el));
        });
        el.addEventListener('mousedown', (e: MouseEvent) => {
          const uci = getElUci(e);
          if (uci) ctrl.playUci(uci);
        });
        checkHover(el, instance);
      },
      postpatch: (_, vnode) => checkHover(vnode.elm as HTMLElement, instance)
    }
  }, [...Array(multiPv).keys()].map(function(i) {
    if (!pvs[i]) return h('div.pv');
    const san = pv2san(node.fen, threat, pvs[i].moves.slice(0, 12), pvs[i].win, node.ply);
    return h('div.pv', threat ? {} : {
      attrs: { 'data-uci': scan2uci(pvs[i].moves[0]) }
    }, [
      multiPv > 1 ? h('strong', defined(pvs[i].win) ? ('#' + pvs[i].win) : renderEval(pvs[i].cp!)) : null,
      h('span', san)
    ]);
  }));
}
