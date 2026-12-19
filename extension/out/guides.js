"use strict";
Object.defineProperty(exports, "__esModule", { value: true });
exports.buildGuides = buildGuides;
exports.activeFrame = activeFrame;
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
const analyzer_1 = require("./analyzer");
function buildGuides(lines, o) {
    const frames = [];
    const stack = [];
    const info = [];
    const OPEN_END = /(?:[,(+\-*\/%=<>]|\b(?:and|or|not))\s*$/;
    let cont = false;
    for (let i = 0; i < lines.length; i++) {
        const code = (0, analyzer_1.scanLine)(lines[i]).code.trim();
        if (!code) {
            info.push({ kind: 'blank', path: stack.slice(), frame: -1 });
            continue;
        }
        const isCont = cont;
        cont = OPEN_END.test(code);
        if (isCont) {
            info.push({ kind: 'blank', path: stack.slice(), frame: -1 });
            continue;
        }
        const wm = /^[A-Za-z_]\w*/.exec(code);
        const word = wm ? wm[0] : '';
        const rest = code.slice(word.length);
        const opens = word === 'if' || word === 'while' ||
            ((word === 'mod' || word === 'def') && /^\s+[A-Za-z_]/.test(rest));
        if (opens) {
            const path = stack.slice();
            frames.push({ open: i, close: -1, depth: stack.length });
            const id = frames.length - 1;
            info.push({ kind: 'child', path, frame: id });
            stack.push(id);
        }
        else if ((word === 'elif' || word === 'else') && stack.length) {
            info.push({ kind: 'header', path: stack.slice(0, -1), frame: stack[stack.length - 1] });
        }
        else if (word === 'end' && stack.length) {
            const id = stack[stack.length - 1];
            info.push({ kind: 'end', path: stack.slice(0, -1), frame: id });
            frames[id].close = i;
            stack.pop();
        }
        else {
            info.push({ kind: 'child', path: stack.slice(), frame: -1 });
        }
    }
    // last direct child line of each frame
    const lastChild = new Array(frames.length).fill(-1);
    info.forEach((li, i) => {
        if (li.kind === 'child' && li.path.length)
            lastChild[li.path[li.path.length - 1]] = i;
    });
    const out = info.map((li, i) => {
        const g = [];
        if (li.kind === 'blank') {
            // verticals only, through blank / comment / continuation lines
            const p = li.path;
            for (let a = 0; a < p.length; a++) {
                const nextOpen = a + 1 < p.length ? frames[p[a + 1]].open : i;
                if (lastChild[p[a]] > nextOpen)
                    g.push({ col: a * o.step, text: '│', frame: p[a] });
            }
            return g;
        }
        const p = li.path;
        const D = p.length;
        if (li.kind === 'child') {
            for (let a = 0; a < D - 1; a++) {
                if (lastChild[p[a]] > frames[p[a + 1]].open)
                    g.push({ col: a * o.step, text: '│', frame: p[a] });
            }
            if (D > 0) {
                const last = lastChild[p[D - 1]] <= i;
                const corner = last ? (o.rounded ? '╰' : '└') : '├';
                const n = Math.max(0, Math.min(o.dashes, o.step - 2));
                g.push({ col: (D - 1) * o.step, text: corner + '─'.repeat(n), frame: p[D - 1] });
            }
        }
        else {
            // header (elif/else) or end: same indent as the opener, verticals only
            for (let a = 0; a < D; a++) {
                const next = a + 1 < D ? frames[p[a + 1]].open : frames[li.frame].open;
                if (lastChild[p[a]] > next)
                    g.push({ col: a * o.step, text: '│', frame: p[a] });
            }
        }
        return g;
    });
    return { frames, lines: out };
}
/** Innermost frame that contains `line` (opener, body, header or end), or -1. */
function activeFrame(model, line) {
    let best = -1;
    model.frames.forEach((f, id) => {
        const end = f.close < 0 ? Number.MAX_SAFE_INTEGER : f.close;
        if (line >= f.open && line <= end && (best < 0 || f.depth > model.frames[best].depth))
            best = id;
    });
    return best;
}
//# sourceMappingURL=guides.js.map