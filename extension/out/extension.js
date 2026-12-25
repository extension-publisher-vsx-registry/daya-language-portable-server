"use strict";
var __createBinding = (this && this.__createBinding) || (Object.create ? (function(o, m, k, k2) {
    if (k2 === undefined) k2 = k;
    var desc = Object.getOwnPropertyDescriptor(m, k);
    if (!desc || ("get" in desc ? !m.__esModule : desc.writable || desc.configurable)) {
      desc = { enumerable: true, get: function() { return m[k]; } };
    }
    Object.defineProperty(o, k2, desc);
}) : (function(o, m, k, k2) {
    if (k2 === undefined) k2 = k;
    o[k2] = m[k];
}));
var __setModuleDefault = (this && this.__setModuleDefault) || (Object.create ? (function(o, v) {
    Object.defineProperty(o, "default", { enumerable: true, value: v });
}) : function(o, v) {
    o["default"] = v;
});
var __importStar = (this && this.__importStar) || (function () {
    var ownKeys = function(o) {
        ownKeys = Object.getOwnPropertyNames || function (o) {
            var ar = [];
            for (var k in o) if (Object.prototype.hasOwnProperty.call(o, k)) ar[ar.length] = k;
            return ar;
        };
        return ownKeys(o);
    };
    return function (mod) {
        if (mod && mod.__esModule) return mod;
        var result = {};
        if (mod != null) for (var k = ownKeys(mod), i = 0; i < k.length; i++) if (k[i] !== "default") __createBinding(result, mod, k[i]);
        __setModuleDefault(result, mod);
        return result;
    };
})();
Object.defineProperty(exports, "__esModule", { value: true });
exports.findDayaExecutable = findDayaExecutable;
exports.activate = activate;
exports.deactivate = deactivate;
const vscode = __importStar(require("vscode"));
const fs = __importStar(require("fs"));
const path = __importStar(require("path"));
const child_process_1 = require("child_process");
const analyzer_1 = require("./analyzer");
const guides_1 = require("./guides");
let dayaTerminal;
let diagnosticCollection;
let closingLabelDecoration;
let importPackageDecoration;
let guideDecoration;
let guideActiveDecoration;
let extContext;
const timers = new Map();
const DAYA_KEYWORDS = [
    'if', 'elif', 'else', 'end', 'while', 'for', 'in', 'break', 'cont', 'continue', 'pass',
    'mod', 'def', 'ret', 'return', 'import', 'from', 'as', 'class', 'with',
    'try', 'except', 'finally', 'raise', 'yield', 'lambda', 'is',
    'true', 'false', 'True', 'False', 'None', 'and', 'or', 'not',
    ...analyzer_1.BUILTINS
];
/**
 * Automatically locate daya.exe (or ./daya on Linux/macOS) from:
 * 1. User setting `daya.executablePath`
 * 2. Active workspace folders
 * 3. Parent directories of the target .dya file (up to 5 levels)
 * 4. System PATH
 */
function findDayaExecutable(targetFile) {
    const exeName = process.platform === 'win32' ? 'daya.exe' : 'daya';
    const cfg = vscode.workspace.getConfiguration('daya').get('executablePath', '').trim();
    if (cfg && fs.existsSync(cfg)) {
        return cfg;
    }
    const folders = vscode.workspace.workspaceFolders || [];
    for (const folder of folders) {
        const candidate = path.join(folder.uri.fsPath, exeName);
        if (fs.existsSync(candidate)) {
            return candidate;
        }
    }
    if (targetFile) {
        let dir = path.dirname(targetFile);
        for (let i = 0; i < 6; i++) {
            const candidate = path.join(dir, exeName);
            if (fs.existsSync(candidate)) {
                return candidate;
            }
            const parent = path.dirname(dir);
            if (parent === dir)
                break;
            dir = parent;
        }
    }
    const pathEnv = process.env.PATH || '';
    for (const entry of pathEnv.split(path.delimiter)) {
        if (!entry)
            continue;
        const candidate = path.join(entry, exeName);
        if (fs.existsSync(candidate)) {
            return candidate;
        }
    }
    const standardCandidates = process.platform === 'win32'
        ? [
            path.join(process.env.ProgramFiles || 'C:\\Program Files', 'DayaLanguage', 'daya.exe'),
            path.join(process.env.LOCALAPPDATA || '', 'Programs', 'Daya', 'daya.exe')
        ]
        : [
            path.join(process.env.HOME || '', '.local', 'bin', 'daya'),
            '/usr/local/bin/daya',
            '/data/data/com.termux/files/usr/bin/daya'
        ];
    for (const candidate of standardCandidates) {
        if (candidate && fs.existsSync(candidate)) {
            return candidate;
        }
    }
    return undefined;
}
/** PowerShell needs the call operator `&` before a quoted path; POSIX shells must not get it. */
function shellCall(exe) {
    return process.platform === 'win32' ? `& "${exe}"` : `"${exe}"`;
}
function getDayaTerminal(cwd) {
    if (dayaTerminal && dayaTerminal.exitStatus === undefined) {
        return dayaTerminal;
    }
    dayaTerminal = vscode.window.createTerminal({ name: 'Daya Runner', cwd });
    return dayaTerminal;
}
async function runDayaFile(uri) {
    const targetUri = uri ?? vscode.window.activeTextEditor?.document.uri;
    if (!targetUri || targetUri.scheme !== 'file') {
        vscode.window.showErrorMessage('Open or select a .dya file to run.');
        return;
    }
    const doc = vscode.workspace.textDocuments.find((d) => d.uri.fsPath === targetUri.fsPath);
    if (doc && doc.isDirty) {
        await doc.save();
    }
    const filePath = targetUri.fsPath;
    const dayaExe = findDayaExecutable(filePath);
    if (!dayaExe) {
        vscode.window.showErrorMessage('Could not find daya.exe. Set "daya.executablePath" or place daya.exe in your workspace.');
        return;
    }
    const exeDir = path.dirname(dayaExe);
    const relFile = path.relative(exeDir, filePath);
    const argFile = relFile && !relFile.startsWith('..') ? relFile : filePath;
    const term = getDayaTerminal(exeDir);
    term.show(true);
    term.sendText(`${shellCall(dayaExe)} "${argFile}"`);
}
async function buildDayaExe(uri) {
    const targetUri = uri ?? vscode.window.activeTextEditor?.document.uri;
    if (!targetUri || targetUri.scheme !== 'file') {
        vscode.window.showErrorMessage('Open or select a .dya file to build.');
        return;
    }
    const filePath = targetUri.fsPath;
    const dayaExe = findDayaExecutable(filePath);
    if (!dayaExe) {
        vscode.window.showErrorMessage('Could not find daya.exe.');
        return;
    }
    const mode = await vscode.window.showQuickPick(['terminal', 'gui', 'web'], {
        placeHolder: 'Select build mode (terminal | gui | web)'
    });
    if (!mode)
        return;
    const base = path.basename(filePath, '.dya');
    const outName = process.platform === 'win32' ? `${base}.exe` : base;
    const exeDir = path.dirname(dayaExe);
    const iconPath = path.join(exeDir, 'icon', 'icon.ico');
    const iconArg = fs.existsSync(iconPath) ? ` "${iconPath}"` : '';
    const term = getDayaTerminal(exeDir);
    term.show(true);
    term.sendText(`${shellCall(dayaExe)} build "${filePath}" "${outName}" ${mode}${iconArg}`);
}
function registerWindowsAssociation(silent) {
    if (process.platform !== 'win32') {
        if (!silent) {
            vscode.window.showInformationMessage('Windows Registry association is only needed on Windows.');
        }
        return;
    }
    const dayaExe = findDayaExecutable();
    if (!dayaExe) {
        if (!silent) {
            vscode.window.showErrorMessage('Could not find daya.exe to register .dya association.');
        }
        return;
    }
    const exeDir = path.dirname(dayaExe);
    (0, child_process_1.execFile)(dayaExe, ['register'], { cwd: exeDir }, (err, stdout, stderr) => {
        if (err) {
            if (!silent) {
                vscode.window.showErrorMessage(`Failed to register .dya association: ${stderr || err.message}`);
            }
            return;
        }
        if (!silent) {
            vscode.window.showInformationMessage(`Daya .dya icon & Windows Registry registered! ${stdout.trim()}`);
        }
    });
}
function updateDiagnostics(doc) {
    if (doc.languageId !== 'daya')
        return;
    const enabled = vscode.workspace.getConfiguration('daya').get('enableDiagnostics', true);
    if (!enabled) {
        diagnosticCollection.delete(doc.uri);
        return;
    }
    const lines = [];
    for (let i = 0; i < doc.lineCount; i++)
        lines.push(doc.lineAt(i).text);
    const { issues } = (0, analyzer_1.analyze)(lines);
    const diagnostics = issues.map((it) => {
        const d = new vscode.Diagnostic(new vscode.Range(it.line, it.startCol, it.line, Math.max(it.endCol, it.startCol + 1)), it.message, it.severity === 'error' ? vscode.DiagnosticSeverity.Error : vscode.DiagnosticSeverity.Warning);
        d.code = it.code;
        d.source = 'daya';
        return d;
    });
    diagnosticCollection.set(doc.uri, diagnostics);
}
const PRESETS = {
    'pygo-dark': { comment: '#6E7681', keyword: '#C586C0', declaration: '#569CD6', package: '#4ADE80', builtin: '#DCDCAA', api: '#4EC9B0', string: '#CE9178', number: '#B5CEA8', boolean: '#569CD6', variable: '#9CDCFE', operator: '#D4D4D4' },
    'midnight': { comment: '#5F7E97', keyword: '#C792EA', declaration: '#82AAFF', package: '#7FDBCA', builtin: '#ECC48D', api: '#21C7A8', string: '#F78C6C', number: '#F78C6C', boolean: '#FF5874', variable: '#ADDB67', operator: '#89DDFF' },
    'monokai': { comment: '#75715E', keyword: '#F92672', declaration: '#66D9EF', package: '#A6E22E', builtin: '#A6E22E', api: '#66D9EF', string: '#E6DB74', number: '#AE81FF', boolean: '#AE81FF', variable: '#F8F8F2', operator: '#F92672' },
    'light': { comment: '#6E7781', keyword: '#8250DF', declaration: '#0550AE', package: '#1A7F37', builtin: '#953800', api: '#0A7B83', string: '#0A3069', number: '#116329', boolean: '#0550AE', variable: '#24292F', operator: '#CF222E' }
};
function presetColor(key) {
    const name = vscode.workspace.getConfiguration('daya').get('colors.preset', 'default');
    return PRESETS[name]?.[key];
}
const HEX = /^#(?:[0-9a-f]{3,4}|[0-9a-f]{6}|[0-9a-f]{8})$/i;
/** A user hex colour if valid, otherwise a theme colour (so it adapts to any theme). */
function colorSetting(key, themeColor) {
    const v = (vscode.workspace.getConfiguration('daya').get(key, '') || '').trim();
    return HEX.test(v) ? v : new vscode.ThemeColor(themeColor);
}
function packageColor() {
    const v = (vscode.workspace.getConfiguration('daya').get('colors.package', '') || '').trim();
    return HEX.test(v) ? v : (presetColor('package') ?? '#4ADE80');
}
/** (Re)create decoration types so colour settings take effect immediately. */
function createDecorationTypes() {
    for (const d of [closingLabelDecoration, importPackageDecoration, guideDecoration, guideActiveDecoration]) {
        if (d)
            d.dispose();
    }
    closingLabelDecoration = vscode.window.createTextEditorDecorationType({
        after: { color: colorSetting('closingLabels.color', 'editorLineNumber.foreground'), fontStyle: 'italic' }
    });
    importPackageDecoration = vscode.window.createTextEditorDecorationType({
        color: packageColor(),
        fontWeight: 'bold'
    });
    guideDecoration = vscode.window.createTextEditorDecorationType({
        before: { color: colorSetting('guides.color', 'editorIndentGuide.background1') }
    });
    guideActiveDecoration = vscode.window.createTextEditorDecorationType({
        before: { color: colorSetting('guides.activeColor', 'editorIndentGuide.activeBackground1') }
    });
}
function labelFor(line, mode) {
    const t = line.trim().replace(/\s*;.*$/, '').replace(/\s*:\s*$/, '').replace(/\s+/g, ' ');
    if (mode === 'full')
        return t.length > 28 ? t.slice(0, 27) + '…' : t;
    const m = /^(if|while)\b/.exec(t);
    if (m)
        return m[1];
    const f = /^(?:mod|def)\s+([A-Za-z_]\w*)/.exec(t);
    return f ? `mod ${f[1]}` : t.split(' ')[0];
}
/**
 * Flutter-style tree guides (├── │ └──), closing labels (`// while` after `end`)
 * and the green package name on `import <package>`.
 * Guide glyphs are drawn *on top of* the indentation whitespace with a zero-net-width
 * overlay (negative right margin), so the code itself never moves.
 */
function updateEditorDecorations(editor) {
    if (!editor || editor.document.languageId !== 'daya')
        return;
    const cfg = vscode.workspace.getConfiguration('daya');
    const doc = editor.document;
    const lines = [];
    for (let i = 0; i < doc.lineCount; i++)
        lines.push(doc.lineAt(i).text);
    // ---- import package colour ----
    const importDecos = [];
    for (let i = 0; i < lines.length; i++) {
        const impMatch = /^(\s*import\s+)([A-Za-z_][A-Za-z0-9_]*|"[^"]*")/.exec(lines[i]);
        if (impMatch) {
            const startCol = impMatch[1].length;
            importDecos.push({ range: new vscode.Range(i, startCol, i, startCol + impMatch[2].length) });
        }
    }
    editor.setDecorations(importPackageDecoration, importDecos);
    // ---- closing labels (short by default, only for longer blocks) ----
    const closingDecos = [];
    const mode = cfg.get('closingLabels.mode', 'short');
    const minLines = cfg.get('closingLabels.minLines', 6);
    if (mode !== 'off') {
        for (const blk of (0, analyzer_1.analyze)(lines).blocks) {
            if (blk.close < 0 || blk.close - blk.open < minLines)
                continue;
            const pos = new vscode.Position(blk.close, lines[blk.close].length);
            closingDecos.push({
                range: new vscode.Range(pos, pos),
                renderOptions: { after: { contentText: `  // ${labelFor(lines[blk.open], mode)}` } }
            });
        }
    }
    editor.setDecorations(closingLabelDecoration, closingDecos);
    // ---- tree guides ----
    const normal = [];
    const active = [];
    if (cfg.get('guides.style', 'flutter') === 'flutter') {
        const tab = typeof editor.options.tabSize === 'number' ? editor.options.tabSize : 4;
        const step = Math.max(2, tab);
        const model = (0, guides_1.buildGuides)(lines, {
            step,
            dashes: Math.max(0, cfg.get('guides.dashes', 2)),
            rounded: cfg.get('guides.corner', 'square') === 'rounded'
        });
        const act = cfg.get('guides.highlightActive', true)
            ? (0, guides_1.activeFrame)(model, editor.selection.active.line) : -1;
        const NB = '\u00A0';
        model.lines.forEach((glyphs, i) => {
            if (!glyphs.length)
                return;
            const text = lines[i];
            const indent = text.search(/\S/);
            const hasText = indent >= 0;
            const limit = hasText ? indent : text.length;
            const hasTab = /^\s*\t/.test(text);
            const tails = new Map();
            for (const g of glyphs) {
                const isAct = g.frame === act;
                const col = hasTab ? g.col / step : g.col;
                if (!Number.isInteger(col))
                    continue;
                const room = Math.max(0, Math.min(g.text.length, limit - col));
                if (room > 0) {
                    const t = g.text.slice(0, room);
                    (isAct ? active : normal).push({
                        range: new vscode.Range(i, col, i, col + t.length),
                        renderOptions: { before: { contentText: t, margin: `0 -${t.length}ch 0 0` } }
                    });
                }
                else if (!hasText && col >= text.length) {
                    const arr = tails.get(isAct) ?? [];
                    arr.push({ col, text: g.text });
                    tails.set(isAct, arr);
                }
            }
            // blank lines: draw the guide past the end of the line, padded with no-break spaces
            for (const [isAct, arr] of tails) {
                const start = text.length;
                const end = Math.max(...arr.map((x) => x.col + x.text.length));
                const chars = new Array(end - start).fill(NB);
                for (const x of arr)
                    for (let k = 0; k < x.text.length; k++)
                        chars[x.col - start + k] = x.text[k];
                const pos = new vscode.Position(i, text.length);
                (isAct ? active : normal).push({
                    range: new vscode.Range(pos, pos),
                    renderOptions: { before: { contentText: chars.join(''), margin: `0 -${chars.length}ch 0 0` } }
                });
            }
        });
    }
    editor.setDecorations(guideDecoration, normal);
    editor.setDecorations(guideActiveDecoration, active);
}
/** Write user-chosen token colours (`daya.colors.*`) into editor.tokenColorCustomizations. */
const COLOR_SCOPES = {
    keyword: ['keyword.control', 'keyword.control.daya'],
    declaration: ['storage.type', 'keyword.other.import', 'keyword.operator.logical'],
    builtin: ['support.function', 'support.function.builtin', 'entity.name.function'],
    api: ['support.function.server.daya', 'support.function.gui.daya'],
    string: ['string', 'string.quoted.double'],
    number: ['constant.numeric'],
    boolean: ['constant.language.boolean'],
    comment: ['comment', 'comment.line'],
    variable: ['variable', 'variable.other', 'variable.parameter'],
    operator: ['keyword.operator'],
    package: ['entity.name.package.daya', 'support.module.daya']
};
const RULE_PREFIX = 'daya-custom:';
async function applyTokenColors() {
    const cfg = vscode.workspace.getConfiguration('daya');
    const editorCfg = vscode.workspace.getConfiguration('editor');
    const current = (editorCfg.get('tokenColorCustomizations') ?? {});
    const rules = Array.isArray(current.textMateRules) ? current.textMateRules : [];
    const kept = rules.filter((r) => !(typeof r?.name === 'string' && r.name.startsWith(RULE_PREFIX)));
    const added = [];
    for (const [key, scope] of Object.entries(COLOR_SCOPES)) {
        const own = (cfg.get(`colors.${key}`, '') || '').trim();
        const v = HEX.test(own) ? own : (presetColor(key) ?? '');
        if (HEX.test(v))
            added.push({ name: RULE_PREFIX + key, scope, settings: { foreground: v } });
    }
    if (!added.length && kept.length === rules.length)
        return; // nothing to add or remove
    const next = { ...current, textMateRules: [...kept, ...added] };
    await editorCfg.update('tokenColorCustomizations', next, vscode.ConfigurationTarget.Global);
}
async function resetColors() {
    const cfg = vscode.workspace.getConfiguration('daya');
    for (const key of Object.keys(COLOR_SCOPES)) {
        await cfg.update(`colors.${key}`, undefined, vscode.ConfigurationTarget.Global);
    }
    await cfg.update('colors.preset', undefined, vscode.ConfigurationTarget.Global);
    await applyTokenColors();
    vscode.window.showInformationMessage('Daya: custom colours reset to the theme defaults.');
}
async function pickPreset() {
    const items = [
        { label: 'default', description: 'use the colours of the active VS Code theme' },
        { label: 'pygo-dark', description: 'Python + Go dark palette' },
        { label: 'midnight', description: 'deep blue palette' },
        { label: 'monokai', description: 'classic Monokai palette' },
        { label: 'light', description: 'for light themes' }
    ];
    const pick = await vscode.window.showQuickPick(items, { placeHolder: 'Colour preset for Daya code (works on any VS Code theme)' });
    if (pick) {
        await vscode.workspace.getConfiguration('daya').update('colors.preset', pick.label, vscode.ConfigurationTarget.Global);
    }
}
async function pickTheme() {
    const themes = (extContext.extension.packageJSON.contributes?.themes ?? []).map((t) => ({
        label: t.label, description: t.uiTheme === 'vs' ? 'light' : 'dark'
    }));
    const pick = await vscode.window.showQuickPick(themes, { placeHolder: 'Choose a Daya colour theme' });
    if (pick) {
        await vscode.workspace.getConfiguration('workbench')
            .update('colorTheme', pick.label, vscode.ConfigurationTarget.Global);
    }
}
function scheduleUpdate(doc) {
    if (doc.languageId !== 'daya')
        return;
    const key = doc.uri.toString();
    const prev = timers.get(key);
    if (prev)
        clearTimeout(prev);
    timers.set(key, setTimeout(() => {
        timers.delete(key);
        updateDiagnostics(doc);
        for (const ed of vscode.window.visibleTextEditors) {
            if (ed.document === doc)
                updateEditorDecorations(ed);
        }
    }, 150));
}
/** Folding by real block structure (replaces regex markers, which polluted the minimap). */
class DayaFolding {
    provideFoldingRanges(doc) {
        const lines = [];
        for (let i = 0; i < doc.lineCount; i++)
            lines.push(doc.lineAt(i).text);
        const out = [];
        for (const b of (0, analyzer_1.analyze)(lines).blocks) {
            if (b.close > b.open + 1)
                out.push(new vscode.FoldingRange(b.open, b.close - 1));
        }
        return out;
    }
}
/** Document formatter: re-indents by block depth so indent guides are perfectly straight. */
class DayaFormatter {
    provideDocumentFormattingEdits(doc, options) {
        return this.format(doc, options, 0, doc.lineCount - 1);
    }
    provideDocumentRangeFormattingEdits(doc, _range, options) {
        // Depth depends on everything above, so always compute for the whole file.
        return this.format(doc, options, 0, doc.lineCount - 1);
    }
    format(doc, options, from, to) {
        const unit = options.insertSpaces ? ' '.repeat(options.tabSize) : '\t';
        const src = [];
        for (let i = 0; i < doc.lineCount; i++)
            src.push(doc.lineAt(i).text);
        const out = (0, analyzer_1.formatIndent)(src, unit);
        const edits = [];
        for (let i = from; i <= to; i++) {
            if (out[i] !== src[i]) {
                edits.push(vscode.TextEdit.replace(doc.lineAt(i).range, out[i]));
            }
        }
        return edits;
    }
}
function activate(context) {
    diagnosticCollection = vscode.languages.createDiagnosticCollection('daya');
    extContext = context;
    createDecorationTypes();
    context.subscriptions.push(diagnosticCollection, { dispose: () => [closingLabelDecoration, importPackageDecoration, guideDecoration, guideActiveDecoration].forEach((d) => d.dispose()) }, vscode.commands.registerCommand('daya.pickTheme', pickTheme), vscode.commands.registerCommand('daya.pickPreset', pickPreset), vscode.languages.registerFoldingRangeProvider('daya', new DayaFolding()), vscode.commands.registerCommand('daya.resetColors', resetColors), vscode.window.onDidChangeTextEditorSelection((e) => updateEditorDecorations(e.textEditor)), vscode.window.onDidChangeTextEditorOptions((e) => updateEditorDecorations(e.textEditor)));
    void applyTokenColors();
    context.subscriptions.push(vscode.commands.registerCommand('daya.runFile', runDayaFile), vscode.commands.registerCommand('daya.buildExe', buildDayaExe), vscode.commands.registerCommand('daya.registerAssociation', () => registerWindowsAssociation(false)));
    // Completion provider for Daya keywords & package/pack/ imports
    context.subscriptions.push(vscode.languages.registerCompletionItemProvider('daya', {
        provideCompletionItems() {
            const items = DAYA_KEYWORDS.map((kw) => {
                const item = new vscode.CompletionItem(kw, vscode.CompletionItemKind.Keyword);
                return item;
            });
            // Suggest installed packages from package/pack/
            for (const folder of vscode.workspace.workspaceFolders || []) {
                const packDir = path.join(folder.uri.fsPath, 'package', 'pack');
                if (fs.existsSync(packDir)) {
                    for (const entry of fs.readdirSync(packDir, { withFileTypes: true })) {
                        if (entry.isDirectory() && entry.name !== 'TEMPLATE') {
                            const item = new vscode.CompletionItem(`import ${entry.name}`, vscode.CompletionItemKind.Module);
                            item.detail = `Daya package (package/pack/${entry.name})`;
                            items.push(item);
                        }
                    }
                }
            }
            return items;
        }
    }));
    // Formatter (straight, consistent indentation => straight guides)
    const formatter = new DayaFormatter();
    context.subscriptions.push(vscode.languages.registerDocumentFormattingEditProvider('daya', formatter), vscode.languages.registerDocumentRangeFormattingEditProvider('daya', formatter));
    // Live diagnostics & closing labels
    for (const doc of vscode.workspace.textDocuments)
        updateDiagnostics(doc);
    for (const ed of vscode.window.visibleTextEditors)
        updateEditorDecorations(ed);
    context.subscriptions.push(vscode.workspace.onDidOpenTextDocument((d) => { updateDiagnostics(d); }), vscode.workspace.onDidChangeTextDocument((e) => scheduleUpdate(e.document)), vscode.workspace.onDidCloseTextDocument((d) => diagnosticCollection.delete(d.uri)), vscode.workspace.onDidChangeConfiguration((e) => {
        if (e.affectsConfiguration('daya')) {
            createDecorationTypes();
            if (e.affectsConfiguration('daya.colors'))
                void applyTokenColors();
            for (const d of vscode.workspace.textDocuments)
                updateDiagnostics(d);
            for (const ed of vscode.window.visibleTextEditors)
                updateEditorDecorations(ed);
        }
    }), vscode.window.onDidChangeActiveTextEditor((ed) => updateEditorDecorations(ed)), vscode.window.onDidChangeVisibleTextEditors((eds) => eds.forEach((ed) => updateEditorDecorations(ed))));
    // Auto-register .dya Windows Registry association on activation if enabled
    const autoReg = vscode.workspace.getConfiguration('daya').get('autoRegisterWindowsAssociation', true);
    if (autoReg) {
        registerWindowsAssociation(true);
    }
}
function deactivate() {
    if (dayaTerminal) {
        dayaTerminal.dispose();
    }
}
//# sourceMappingURL=extension.js.map