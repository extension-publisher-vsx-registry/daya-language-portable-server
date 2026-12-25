"use strict";
/**
 * Pure (vscode-free) analysis of Daya (.dya) source.
 * Used by the extension for diagnostics, closing labels and the indent formatter,
 * and testable with plain node.
 */
Object.defineProperty(exports, "__esModule", { value: true });
exports.BUILTINS = void 0;
exports.scanLine = scanLine;
exports.analyze = analyze;
exports.formatIndent = formatIndent;
/** Words that are valid at the start of a statement besides user variables / functions. */
const CONTROL = new Set([
    'if', 'elif', 'else', 'end', 'while', 'for', 'in', 'break', 'cont', 'continue', 'pass',
    'mod', 'def', 'ret', 'return', 'import', 'from', 'class', 'with',
    'try', 'except', 'finally', 'raise'
]);
exports.BUILTINS = [
    'pin', 'print', 'input', 'len', 'rand', 'sleep', 'file_read', 'file_write', 'sys', 'spawn', 'wget',
    'arr_set', 'arr_get',
    'srv_html', 'srv_text', 'srv_json', 'srv_dir', 'srv_stats',
    'srv_listen', 'srv_listen_bg', 'srv_public', 'srv_public_bg',
    'srv_proxy', 'srv_network', 'srv_net_tools', 'srv_auto_dev', 'srv_llama',
    'db_open', 'db_exec', 'db_show', 'srv_db', 'srv_db_post',
    'net_ping', 'net_check', 'fw_status', 'fw_allow',
    'cls', 'color', 'box', 'tui_at', 'tui_rgb', 'tui_bgrgb', 'tui_reset',
    'tui_header', 'tui_card', 'tui_badge', 'tui_line', 'key_poll',
    'gui_win', 'gui_panel', 'gui_label', 'gui_input', 'gui_list',
    'gui_db_refresh', 'gui_btn', 'gui_btn_sql', 'gui_btn_cmd', 'gui_show',
    'gui_msg', 'gui_web', 'gui_icon', 'gui_image',
    'game_win', 'game_clear', 'game_rect', 'game_text', 'game_present',
    'game_key', 'game_image', 'game_beep',
    'audio_play', 'audio_stop', 'video_play', 'tts_speak', 'chart_svg', 'preview',
    'm_sqrt', 'm_sin', 'm_cos', 'm_tan', 'm_log', 'm_pow', 'm_fact',
    'pc_health', 'pc_ram', 'pc_disk', 'pc_battery', 'pc_uptime',
    'anim_spin', 'anim_bar', 'anim_type', 'anim_rainbow',
    'fs_mkdir', 'fs_exists', 'fs_copy', 'fs_rm', 'fs_ls',
    'sec_hash', 'sec_uuid', 'sec_b64e', 'sec_b64d',
    'llama_start', 'llama_ask',
    'str', 'int', 'float', 'bool', 'list', 'dict', 'range', 'enumerate', 'zip',
    'abs', 'min', 'max', 'sum', 'round', 'sorted', 'type', 'isinstance', 'sqrt',
    'open', 'read_file', 'write_file', 'remove', 'getenv', 'setenv', 'dotenv',
    'api_get', 'api_post', 'api_put', 'api_delete', 'api_healthcheck',
    'rest_resource', 'auth_routes', 'bearer',
    'json_parse', 'json_stringify', 'fetch', 'get_json', 'post_json', 'put_json', 'delete_url',
    'assert_eq', 'test_summary'
];
const BUILTIN_SET = new Set(exports.BUILTINS);
/** Strip comments (`;` / `#`) and blank string contents, respecting escapes. */
function scanLine(text) {
    let out = '';
    let inStr = false;
    let strStart = -1;
    for (let c = 0; c < text.length; c++) {
        const ch = text[c];
        if (inStr) {
            if (ch === '\\' && c + 1 < text.length) {
                out += '  ';
                c++;
                continue;
            }
            if (ch === '"') {
                inStr = false;
                out += '"';
            }
            else {
                out += ' ';
            }
            continue;
        }
        if (ch === ';' || ch === '#')
            break;
        if (ch === '"') {
            inStr = true;
            strStart = c;
        }
        out += ch;
    }
    return { code: out, unterminated: inStr, strStart };
}
const OPERATOR_END = /(?:[,(+\-*\/%=<>]|\b(?:and|or|not))\s*$/;
function labelOf(trimmed) {
    return trimmed.replace(/\s*:\s*$/, '').replace(/\s+/g, ' ').slice(0, 36);
}
function analyze(lines) {
    const issues = [];
    const blocks = [];
    const stack = [];
    const frameBlock = new Map();
    let prevContinues = false;
    const add = (line, startCol, endCol, severity, code, message) => issues.push({ line, startCol, endCol, severity, code, message });
    for (let i = 0; i < lines.length; i++) {
        const text = lines[i];
        const sc = scanLine(text);
        if (sc.unterminated) {
            add(i, sc.strStart, text.length, 'error', 'DY001', `Unterminated string literal (missing closing '"'). Suggestion: add a closing " at the end of the string.`);
        }
        const code = sc.code;
        const trimmed = code.trim();
        if (!trimmed)
            continue; // blank or comment-only: does not break a continuation
        const first = code.search(/\S/);
        const last = first + trimmed.length;
        const isContinuation = prevContinues;
        prevContinues = OPERATOR_END.test(trimmed);
        // ---- parentheses (per line) ----
        let depth = 0;
        for (let c = 0; c < code.length; c++) {
            if (code[c] === '(')
                depth++;
            else if (code[c] === ')') {
                depth--;
                if (depth < 0) {
                    add(i, c, c + 1, 'error', 'DY006', `Unexpected ')' without a matching '('.`);
                    depth = 0;
                }
            }
        }
        if (depth > 0 && !prevContinues) {
            add(i, first, last, 'error', 'DY007', `Missing closing parenthesis ')'. Suggestion: add a matching ')' to close the expression.`);
        }
        // ---- division / modulo by zero ----
        const dz = /[\/%]\s*0+(?![\w.])/g;
        let m;
        while ((m = dz.exec(code)) !== null) {
            add(i, m.index, m.index + m[0].length, 'warning', 'DY101', 'Division or modulo by zero. Suggestion: make sure the divisor is not 0.');
        }
        if (isContinuation)
            continue; // remaining checks are statement-level
        const wm = /^[A-Za-z_]\w*/.exec(trimmed);
        const word = wm ? wm[0] : '';
        const rest = trimmed.slice(word.length);
        const restNoColon = rest.replace(/:\s*$/, '').trim();
        switch (word) {
            case 'if':
            case 'while':
            case 'for':
            case 'try': {
                if ((word === 'if' || word === 'while' || word === 'for') && !restNoColon) {
                    add(i, first, last, 'error', 'DY009', `'${word}' needs a condition. Example: ${word} x < 10:`);
                }
                const f = { kind: word, line: i, label: labelOf(trimmed), sawElse: false };
                stack.push(f);
                const b = { kind: word, open: i, close: -1, label: f.label };
                blocks.push(b);
                frameBlock.set(f, b);
                break;
            }
            case 'except':
            case 'finally': {
                const top = stack[stack.length - 1];
                if (!top || top.kind !== 'try') {
                    add(i, first, last, 'error', 'DY004', `'${word}' without a matching 'try'.`);
                }
                break;
            }
            case 'mod':
            case 'def': {
                if (/^\s*"/.test(rest) && word === 'mod') {
                    // `mod "file.dya"` loads a module: not a block
                    if (!/^\s*"[^"]*"\s*$/.test(rest) && !sc.unterminated) {
                        add(i, first, last, 'error', 'DY008', `Unexpected text after module path.`);
                    }
                    break;
                }
                if (!/^\s+[A-Za-z_]\w*/.test(rest)) {
                    add(i, first, last, 'error', 'DY010', word === 'mod'
                        ? `'mod' must be followed by a function name or a "file.dya" path. Example: mod add(a, b):`
                        : `'def' must be followed by a function name. Example: def add(a, b):`);
                }
                const f = { kind: 'fn', line: i, label: labelOf(trimmed), sawElse: false };
                stack.push(f);
                const b = { kind: 'fn', open: i, close: -1, label: f.label };
                blocks.push(b);
                frameBlock.set(f, b);
                break;
            }
            case 'elif':
            case 'else': {
                const top = stack[stack.length - 1];
                if (!top || top.kind !== 'if') {
                    add(i, first, last, 'error', 'DY004', `'${word}' without a matching 'if'.`);
                }
                else if (top.sawElse) {
                    add(i, first, last, 'error', 'DY004', `'${word}' after 'else' is not allowed.`);
                }
                else if (word === 'else') {
                    top.sawElse = true;
                }
                if (word === 'elif' && !restNoColon) {
                    add(i, first, last, 'error', 'DY009', `'elif' needs a condition. Example: elif x == 2:`);
                }
                if (word === 'else' && restNoColon) {
                    add(i, first, last, 'warning', 'DY011', `Unexpected text after 'else'.`);
                }
                break;
            }
            case 'end': {
                if (restNoColon) {
                    add(i, first, last, 'warning', 'DY011', `Unexpected text after 'end'.`);
                }
                const f = stack.pop();
                if (!f) {
                    add(i, first, last, 'error', 'DY003', `Unexpected 'end' without a matching 'if', 'while' or 'mod'.`);
                }
                else {
                    frameBlock.get(f).close = i;
                }
                break;
            }
            case 'break':
            case 'cont':
            case 'continue': {
                let ok = false;
                for (let s = stack.length - 1; s >= 0; s--) {
                    if (stack[s].kind === 'fn')
                        break;
                    if (stack[s].kind === 'while' || stack[s].kind === 'for') {
                        ok = true;
                        break;
                    }
                }
                if (!ok) {
                    add(i, first, last, 'error', 'DY005', `'${word}' can only be used inside a 'while' or 'for' loop.`);
                }
                break;
            }
            case 'import': {
                if (!/^\s+(?:[A-Za-z_]\w*|"[^"]*")\s*$/.test(rest)) {
                    add(i, first, last, 'error', 'DY012', `'import' needs a package name. Example: import mylib`);
                }
                break;
            }
            case 'ret':
            case 'return':
            case 'raise':
            case 'pass':
            case 'global':
                break;
            default: {
                if (word && BUILTIN_SET.has(word))
                    break;
                if (word) {
                    // user variable / function / indexed assignment / method call:
                    // `name = value`, `name += value`, `name(...)`, `name[k] = value`, `name.method(...)`
                    if (!/^\s*(?:[+\-*\/]?=(?!=)|\(|(?:\[|\.[A-Za-z_]\w*).*(?:\(|[+\-*\/]?=(?!=)))/.test(rest)) {
                        add(i, first, last, 'error', 'DY013', `Invalid syntax: '${word}' is not a keyword. Variable assignment must use '='. ` +
                            `Suggestion: write '${word} = value' or call it as '${word}(...)'.`);
                    }
                }
                else if (!/^[}\])"']/.test(trimmed)) {
                    add(i, first, last, 'error', 'DY013', 'Invalid syntax or unexpected token. Suggestion: check keyword spelling, \'=\', quotes, or block \'end\'.');
                }
            }
        }
    }
    for (const f of stack) {
        const what = f.kind === 'fn' ? 'mod' : f.kind;
        const t = lines[f.line];
        const s = t.search(/\S/);
        add(f.line, Math.max(0, s), t.length, 'error', 'DY002', `Unclosed '${what}' block. Suggestion: add a matching 'end' keyword.`);
    }
    return { issues, blocks };
}
/**
 * Re-indent a document by block depth so vertical guides are perfectly straight.
 * `unit` is one indent level (e.g. 4 spaces or a tab).
 */
function formatIndent(lines, unit) {
    const out = [];
    let depth = 0;
    let prevContinues = false;
    let contBase = 0; // indent level of the statement that is being continued
    for (const raw of lines) {
        const t = raw.trim();
        if (!t) {
            out.push('');
            continue;
        }
        const sc = scanLine(raw);
        const code = sc.code.trim();
        if (!code) { // comment-only line
            out.push(unit.repeat(depth) + t);
            continue;
        }
        const isContinuation = prevContinues;
        prevContinues = OPERATOR_END.test(code);
        if (isContinuation) {
            out.push(unit.repeat(contBase + 1) + t);
            continue;
        }
        const wm = /^[A-Za-z_]\w*/.exec(code);
        const word = wm ? wm[0] : '';
        const rest = code.slice(word.length);
        let printDepth = depth;
        let next = depth;
        if (word === 'if' || word === 'while') {
            next = depth + 1;
        }
        else if ((word === 'mod' || word === 'def') && /^\s+[A-Za-z_]/.test(rest)) {
            next = depth + 1;
        }
        else if (word === 'elif' || word === 'else') {
            printDepth = Math.max(0, depth - 1);
        }
        else if (word === 'end') {
            depth = Math.max(0, depth - 1);
            printDepth = depth;
            next = depth;
        }
        out.push(unit.repeat(printDepth) + t);
        contBase = printDepth;
        depth = next;
    }
    return out;
}
//# sourceMappingURL=analyzer.js.map