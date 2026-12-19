/**
 * Flutter-style tree guides for Daya blocks (vscode-free, testable with plain node).
 *
 *   while alive == 1:
 *   ├── if k == 3:
 *   │   ├── j = 0
 *   │   └── cont
 *   │   end
 *   └── k = k + 1
 *   end
 */
import { scanLine } from './analyzer';

export interface Glyph {
  col: number;     // character column where the glyph text starts
  text: string;    // e.g. "│" or "├──"
  frame: number;   // id of the block (frame) this guide belongs to
}

export interface GuideFrame { open: number; close: number; depth: number; }
export interface GuideModel { frames: GuideFrame[]; lines: Glyph[][]; }

export interface GuideOptions { step: number; dashes: number; rounded: boolean; }

type Kind = 'blank' | 'child' | 'header' | 'end';
interface LineInfo { kind: Kind; path: number[]; frame: number; }

export function buildGuides(lines: string[], o: GuideOptions): GuideModel {
  const frames: GuideFrame[] = [];
  const stack: number[] = [];
  const info: LineInfo[] = [];
  const OPEN_END = /(?:[,(+\-*\/%=<>]|\b(?:and|or|not))\s*$/;
  let cont = false;

  for (let i = 0; i < lines.length; i++) {
    const code = scanLine(lines[i]).code.trim();
    if (!code) { info.push({ kind: 'blank', path: stack.slice(), frame: -1 }); continue; }
    const isCont = cont;
    cont = OPEN_END.test(code);
    if (isCont) { info.push({ kind: 'blank', path: stack.slice(), frame: -1 }); continue; }

    const wm = /^[A-Za-z_]\w*/.exec(code);
    const word = wm ? wm[0] : '';
    const rest = code.slice(word.length);
    const opens =
      word === 'if' || word === 'while' ||
      ((word === 'mod' || word === 'def') && /^\s+[A-Za-z_]/.test(rest));

    if (opens) {
      const path = stack.slice();
      frames.push({ open: i, close: -1, depth: stack.length });
      const id = frames.length - 1;
      info.push({ kind: 'child', path, frame: id });
      stack.push(id);
    } else if ((word === 'elif' || word === 'else') && stack.length) {
      info.push({ kind: 'header', path: stack.slice(0, -1), frame: stack[stack.length - 1] });
    } else if (word === 'end' && stack.length) {
      const id = stack[stack.length - 1];
      info.push({ kind: 'end', path: stack.slice(0, -1), frame: id });
      frames[id].close = i;
      stack.pop();
    } else {
      info.push({ kind: 'child', path: stack.slice(), frame: -1 });
    }
  }

  // last direct child line of each frame
  const lastChild = new Array<number>(frames.length).fill(-1);
  info.forEach((li, i) => {
    if (li.kind === 'child' && li.path.length) lastChild[li.path[li.path.length - 1]] = i;
  });

  const out: Glyph[][] = info.map((li, i) => {
    const g: Glyph[] = [];
    if (li.kind === 'blank') {
      // verticals only, through blank / comment / continuation lines
      const p = li.path;
      for (let a = 0; a < p.length; a++) {
        const nextOpen = a + 1 < p.length ? frames[p[a + 1]].open : i;
        if (lastChild[p[a]] > nextOpen) g.push({ col: a * o.step, text: '│', frame: p[a] });
      }
      return g;
    }
    const p = li.path;
    const D = p.length;
    if (li.kind === 'child') {
      for (let a = 0; a < D - 1; a++) {
        if (lastChild[p[a]] > frames[p[a + 1]].open) g.push({ col: a * o.step, text: '│', frame: p[a] });
      }
      if (D > 0) {
        const last = lastChild[p[D - 1]] <= i;
        const corner = last ? (o.rounded ? '╰' : '└') : '├';
        const n = Math.max(0, Math.min(o.dashes, o.step - 2));
        g.push({ col: (D - 1) * o.step, text: corner + '─'.repeat(n), frame: p[D - 1] });
      }
    } else {
      // header (elif/else) or end: same indent as the opener, verticals only
      for (let a = 0; a < D; a++) {
        const next = a + 1 < D ? frames[p[a + 1]].open : frames[li.frame].open;
        if (lastChild[p[a]] > next) g.push({ col: a * o.step, text: '│', frame: p[a] });
      }
    }
    return g;
  });

  return { frames, lines: out };
}

/** Innermost frame that contains `line` (opener, body, header or end), or -1. */
export function activeFrame(model: GuideModel, line: number): number {
  let best = -1;
  model.frames.forEach((f, id) => {
    const end = f.close < 0 ? Number.MAX_SAFE_INTEGER : f.close;
    if (line >= f.open && line <= end && (best < 0 || f.depth > model.frames[best].depth)) best = id;
  });
  return best;
}
