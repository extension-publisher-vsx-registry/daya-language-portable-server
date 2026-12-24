/* Lexer, parser, values, garbage collector and tree-walking evaluator. */

/* ---------------------------------------------------------------- values */
typedef enum { V_NIL, V_INT, V_FLT, V_STR, V_LIST, V_DICT, V_FUNC } VType;
typedef struct Obj Obj;
typedef struct Node Node;
typedef struct Sym Sym;
typedef struct { VType t; union { int64_t i; double f; Obj *o; Node *fn; } u; } Value;
struct Obj {
    VType t; unsigned char mark, pinned;
    Obj *next;
    size_t n, cap;       /* string length, or item count */
    char *s;             /* string bytes */
    Value *items;        /* list items, or dict values */
    Value *keys;         /* dict keys */
};
struct Sym { char *name; Value global; int defined; Node *func; int builtin; Sym *next; };
typedef struct { Sym *sym; Value v; } Local;
typedef struct Scope { Local *v; int n, cap; Sym **globals; int nglobals; struct Scope *up; } Scope;

static Obj *g_objects; static size_t g_alloc_bytes, g_gc_limit = 8u << 20;
static Value *g_arena; static size_t g_arena_n, g_arena_cap;
static Scope *g_scope;
static jmp_buf *g_catch; static char g_errmsg[1024];
static const char *g_file = "?"; static int g_line = 0, g_depth = 0;

static Value V_NIL_(void) { Value v; v.t = V_NIL; v.u.i = 0; return v; }
static Value V_INT_(int64_t i) { Value v; v.t = V_INT; v.u.i = i; return v; }
static Value V_FLT_(double f) { Value v; v.t = V_FLT; v.u.f = f; return v; }

static void rt_error(const char *f, ...) {
    char m[900]; va_list a; va_start(a, f); vsnprintf(m, sizeof m, f, a); va_end(a);
    snprintf(g_errmsg, sizeof g_errmsg, "%s (%s line %d)", m, g_file, g_line);
    if (g_catch) longjmp(*g_catch, 1);
    fflush(stdout);
    fprintf(stderr, "Daya Error: %s\n", g_errmsg);
    exit(1);
}
static void protect(Value v) {
    if (v.t < V_STR || v.t > V_DICT) return;
    if (g_arena_n == g_arena_cap) {
        g_arena_cap = g_arena_cap ? g_arena_cap * 2 : 1024;
        g_arena = (Value *)realloc(g_arena, g_arena_cap * sizeof *g_arena);
    }
    g_arena[g_arena_n++] = v;
}
static Value new_obj(VType t) {
    Obj *o = (Obj *)calloc(1, sizeof *o);
    if (!o) { fputs("daya: out of memory\n", stderr); exit(70); }
    o->t = t; o->next = g_objects; g_objects = o;
    g_alloc_bytes += sizeof *o;
    Value v; v.t = t; v.u.o = o; protect(v); return v;
}
static Value V_STRN_(const char *s, size_t n) {
    Value v = new_obj(V_STR);
    v.u.o->s = (char *)malloc(n + 1);
    if (!v.u.o->s) rt_error("out of memory");
    if (n) memcpy(v.u.o->s, s, n);
    v.u.o->s[n] = 0; v.u.o->n = n; g_alloc_bytes += n;
    return v;
}
static Value V_STR_(const char *s) { return V_STRN_(s ? s : "", s ? strlen(s) : 0); }
static Value V_LIST_(void) { return new_obj(V_LIST); }
static Value V_DICT_(void) { return new_obj(V_DICT); }
static void obj_reserve(Obj *o, size_t need) {
    if (need <= o->cap) return;
    size_t c = o->cap ? o->cap * 2 : 8; while (c < need) c *= 2;
    o->items = (Value *)realloc(o->items, c * sizeof(Value));
    if (o->t == V_DICT) o->keys = (Value *)realloc(o->keys, c * sizeof(Value));
    if (!o->items || (o->t == V_DICT && !o->keys)) rt_error("out of memory");
    g_alloc_bytes += (c - o->cap) * sizeof(Value);
    o->cap = c;
}
static void list_push(Value l, Value v) { obj_reserve(l.u.o, l.u.o->n + 1); l.u.o->items[l.u.o->n++] = v; }
static int val_eq(Value a, Value b);
static long dict_find(Obj *d, Value k) {
    for (size_t i = 0; i < d->n; i++) if (val_eq(d->keys[i], k)) return (long)i;
    return -1;
}
static void dict_set(Value d, Value k, Value v) {
    long i = dict_find(d.u.o, k);
    if (i >= 0) { d.u.o->items[i] = v; return; }
    obj_reserve(d.u.o, d.u.o->n + 1);
    d.u.o->keys[d.u.o->n] = k; d.u.o->items[d.u.o->n++] = v;
}

/* ---------------------------------------------------------------- garbage collector */
static void gc_mark(Value v) {
    if (v.t < V_STR || v.t > V_DICT) return;
    Obj *o = v.u.o;
    if (o->mark) return;
    o->mark = 1;
    if (o->t == V_LIST || o->t == V_DICT)
        for (size_t i = 0; i < o->n; i++) { gc_mark(o->items[i]); if (o->t == V_DICT) gc_mark(o->keys[i]); }
}
static Sym *g_syms[1024];
static void gc_run(void) {
    for (int h = 0; h < 1024; h++) for (Sym *s = g_syms[h]; s; s = s->next) if (s->defined) gc_mark(s->global);
    for (Scope *sc = g_scope; sc; sc = sc->up) for (int i = 0; i < sc->n; i++) gc_mark(sc->v[i].v);
    for (size_t i = 0; i < g_arena_n; i++) gc_mark(g_arena[i]);
    Obj **p = &g_objects; size_t live = 0;
    while (*p) {
        Obj *o = *p;
        if (o->mark || o->pinned) { o->mark = 0; live += sizeof *o + o->n + o->cap * sizeof(Value); p = &o->next; }
        else { *p = o->next; free(o->s); free(o->items); free(o->keys); free(o); }
    }
    g_alloc_bytes = live;
    g_gc_limit = live * 2 > (8u << 20) ? live * 2 : (8u << 20);
}

/* ---------------------------------------------------------------- symbols */
static Sym *intern(const char *name) {
    unsigned h = 2166136261u;
    for (const char *p = name; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    for (Sym *s = g_syms[h & 1023]; s; s = s->next) if (!strcmp(s->name, name)) return s;
    Sym *s = (Sym *)calloc(1, sizeof *s);
    s->name = strdup(name); s->builtin = -1; s->next = g_syms[h & 1023]; g_syms[h & 1023] = s;
    return s;
}

/* ---------------------------------------------------------------- lexer */
typedef enum { TK_EOF, TK_NL, TK_NUM, TK_FNUM, TK_STR, TK_FSTR, TK_NAME, TK_OP } TKind;
typedef struct { TKind k; int line, indent, space; char *s; size_t len; int64_t i; double f; } Tok;
typedef struct { Tok *t; int n, cap, pos; } Lexed;

static void tok_push(Lexed *L, Tok t) {
    if (L->n == L->cap) { L->cap = L->cap ? L->cap * 2 : 256; L->t = (Tok *)realloc(L->t, L->cap * sizeof(Tok)); }
    L->t[L->n++] = t;
}
static void lex(const char *p, Lexed *L, int line) {
    int indent = 0, at_start = 1, depth = 0, space = 1;
    static const char *ops[] = { "**=", "//=", "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", "%=", "**", "//", "&&", "||", "->", NULL };
    if (!strncmp(p, "\xEF\xBB\xBF", 3)) p += 3;
    while (*p) {
        if (*p == ' ' || *p == '\t' || *p == '\r') { if (at_start) indent += *p == '\t' ? 4 : (*p == ' '); space = 1; p++; continue; }
        if (*p == '#' || (*p == ';' && !depth)) { while (*p && *p != '\n') p++; continue; }
        if (*p == '\n') {
            if (!depth) { Tok t = {0}; t.k = TK_NL; t.line = line; t.indent = indent; tok_push(L, t); at_start = 1; indent = 0; }
            line++; p++; space = 1; continue;
        }
        Tok t = {0}; t.line = line; t.indent = indent; t.space = space; space = 0; at_start = 0;
        int fstr = (*p == 'f' && (p[1] == '"' || p[1] == '\''));
        if (fstr) p++;
        if (*p == '"' || *p == '\'') {
            char q = *p; int triple = p[1] == q && p[2] == q;
            p += triple ? 3 : 1;
            Buf b = {0}; buf_add(&b, "", 0);
            while (*p && !(*p == q && (!triple || (p[1] == q && p[2] == q)))) {
                if (*p == '\n') { if (!triple) break; line++; }
                if (*p == '\\' && p[1]) {
                    p++;
                    char c = *p == 'n' ? '\n' : *p == 'r' ? '\r' : *p == 't' ? '\t' : *p == 'e' ? 27 : *p;
                    buf_add(&b, &c, 1); p++;
                } else buf_add(&b, p++, 1);
            }
            if (*p != q) { g_line = t.line; rt_error("unterminated string"); }
            p += triple ? 3 : 1;
            t.k = fstr ? TK_FSTR : TK_STR; t.s = b.p; t.len = b.n;
        } else if (isdigit((unsigned char)*p)) {
            const char *s = p; char *end;
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { t.k = TK_NUM; t.i = (int64_t)strtoull(p, &end, 16); p = end; }
            else {
                while (isdigit((unsigned char)*p) || *p == '_') p++;
                if (*p == '.' && isdigit((unsigned char)p[1])) { t.k = TK_FNUM; t.f = strtod(s, &end); p = end; }
                else { t.k = TK_NUM; t.i = 0; for (; s < p; s++) if (*s != '_') t.i = (int64_t)((uint64_t)t.i * 10 + (uint64_t)(*s - '0')); }
            }
        } else if (isalpha((unsigned char)*p) || *p == '_' || (unsigned char)*p >= 0x80) {
            const char *s = p;
            while (isalnum((unsigned char)*p) || *p == '_' || (unsigned char)*p >= 0x80) p++;
            t.k = TK_NAME; t.s = (char *)malloc((size_t)(p - s) + 1); memcpy(t.s, s, (size_t)(p - s)); t.s[p - s] = 0;
        } else {
            int n = 1;
            for (int i = 0; ops[i]; i++) if (!strncmp(p, ops[i], strlen(ops[i]))) { n = (int)strlen(ops[i]); break; }
            t.k = TK_OP; t.s = (char *)calloc(1, 4); memcpy(t.s, p, (size_t)n); p += n;
            if (strchr("([{", t.s[0])) depth++;
            if (strchr(")]}", t.s[0]) && depth) depth--;
        }
        tok_push(L, t);
    }
    Tok t = {0}; t.k = TK_NL; t.line = line; tok_push(L, t);
    t.k = TK_EOF; t.indent = -1; tok_push(L, t);
}

/* ---------------------------------------------------------------- AST */
typedef enum {
    N_NUM, N_FNUM, N_STR, N_NAME, N_LIST, N_DICT, N_TUPLE, N_BIN, N_AND, N_OR, N_NOT, N_NEG, N_COND,
    N_CALL, N_BUILTIN, N_METHOD, N_INDEX, N_SLICE, N_FSTR,
    N_BLOCK, N_EXPR, N_ASSIGN, N_PRINT, N_IF, N_WHILE, N_FOR, N_BREAK, N_CONT, N_RET, N_DEF,
    N_IMPORT, N_TRY, N_RAISE, N_GLOBAL, N_PASS, N_RUNFILE
} NKind;
struct Node {
    NKind k; int line; const char *file;
    Node **kid; int nkid;
    Sym *sym, **params; int nparams;
    Value val; char op[4];
};
static Node *node(NKind k, int line) {
    Node *n = (Node *)calloc(1, sizeof *n); n->k = k; n->line = line; n->file = g_file; return n;
}
static Node *add(Node *p, Node *c) {
    p->kid = (Node **)realloc(p->kid, (size_t)(p->nkid + 1) * sizeof *p->kid); p->kid[p->nkid++] = c; return p;
}
static Value const_str(const char *s, size_t n) {
    Value v = V_STRN_(s, n); v.u.o->pinned = 1; return v;
}

/* ---------------------------------------------------------------- parser */
typedef struct { Lexed L; } Parser;
static int bi_lookup(const char *name, int *min, int *max, int *flags);
#define BI_COMMAND 1   /* may be written without parentheses */
#define BI_VALUE   2   /* command form yields a value, arguments bind tightly */

#define CUR (P->L.t[P->L.pos])
#define NEXT (P->L.t[P->L.pos + 1])
static void perr(Parser *P, const char *m) {
    g_line = CUR.line;
    rt_error("syntax: %s near '%s'", m, CUR.k == TK_NL ? "end of line" : CUR.k == TK_EOF ? "end of file" : CUR.s ? CUR.s : "number");
}
static int is_op(Parser *P, const char *o) { return CUR.k == TK_OP && !strcmp(CUR.s, o); }
static int is_kw(Parser *P, const char *o) { return CUR.k == TK_NAME && !strcmp(CUR.s, o); }
static int eat_op(Parser *P, const char *o) { if (is_op(P, o)) { P->L.pos++; return 1; } return 0; }
static int eat_kw(Parser *P, const char *o) { if (is_kw(P, o)) { P->L.pos++; return 1; } return 0; }
static void need_op(Parser *P, const char *o) { if (!eat_op(P, o)) { char m[32]; snprintf(m, sizeof m, "expected '%s'", o); perr(P, m); } }

static Node *p_expr(Parser *P);
static Node *p_unary(Parser *P);

static void p_args(Parser *P, Node *call, const char *close) {
    while (!is_op(P, close)) {
        add(call, p_expr(P));
        if (!eat_op(P, ",")) break;
    }
    need_op(P, close);
}
static int line_ends(Parser *P) { return CUR.k == TK_NL || CUR.k == TK_EOF || is_op(P, ")") || is_op(P, "]") || is_op(P, "}") || is_op(P, ":") || is_kw(P, "end"); }
static Node *p_command(Parser *P, int bi, int max, int flags, int line) {
    Node *n = node(N_BUILTIN, line); n->val = V_INT_(bi);
    while (n->nkid < max && !line_ends(P) && !is_op(P, ",")) {
        if (flags & BI_VALUE) {
            add(n, p_unary(P));
            if (n->nkid >= max) break;
        } else { add(n, p_expr(P)); eat_op(P, ","); }
        if (flags & BI_VALUE) eat_op(P, ",");
        if ((flags & BI_VALUE) && CUR.k == TK_OP && !is_op(P, "(")) break;
    }
    return n;
}
static Node *p_fstring(const char *s, int line);
static Node *p_primary(Parser *P) {
    Tok *t = &CUR; int line = t->line; Node *n;
    if (t->k == TK_NUM) { P->L.pos++; n = node(N_NUM, line); n->val = V_INT_(t->i); return n; }
    if (t->k == TK_FNUM) { P->L.pos++; n = node(N_FNUM, line); n->val = V_FLT_(t->f); return n; }
    if (t->k == TK_STR) { P->L.pos++; n = node(N_STR, line); n->val = const_str(t->s, t->len); return n; }
    if (t->k == TK_FSTR) { P->L.pos++; return p_fstring(t->s, line); }
    if (eat_op(P, "(")) {
        if (eat_op(P, ")")) return node(N_TUPLE, line);
        n = p_expr(P);
        if (is_op(P, ",")) {
            Node *tp = add(node(N_TUPLE, line), n);
            while (eat_op(P, ",") && !is_op(P, ")")) add(tp, p_expr(P));
            n = tp;
        }
        need_op(P, ")"); return n;
    }
    if (eat_op(P, "[")) {
        n = node(N_LIST, line);
        p_args(P, n, "]"); return n;
    }
    if (eat_op(P, "{")) {
        n = node(N_DICT, line);
        while (!is_op(P, "}")) { add(n, p_expr(P)); need_op(P, ":"); add(n, p_expr(P)); if (!eat_op(P, ",")) break; }
        need_op(P, "}"); return n;
    }
    if (t->k == TK_NAME) {
        P->L.pos++;
        if (!strcmp(t->s, "true") || !strcmp(t->s, "True")) { n = node(N_NUM, line); n->val = V_INT_(1); return n; }
        if (!strcmp(t->s, "false") || !strcmp(t->s, "False")) { n = node(N_NUM, line); n->val = V_INT_(0); return n; }
        if (!strcmp(t->s, "None") || !strcmp(t->s, "nil")) { n = node(N_NUM, line); n->val = V_NIL_(); return n; }
        Sym *s = intern(t->s);
        if (is_op(P, "(") && !CUR.space) {           /* name(...) */
            P->L.pos++;
            n = node(N_CALL, line); n->sym = s; p_args(P, n, ")"); return n;
        }
        int mn, mx, fl, bi = bi_lookup(t->s, &mn, &mx, &fl);
        if (bi >= 0 && (fl & BI_VALUE) && !s->defined && !is_op(P, "="))
            return p_command(P, bi, mx, fl, line);
        n = node(N_NAME, line); n->sym = s; return n;
    }
    perr(P, "expected a value");
    return NULL;
}
static Node *p_postfix(Parser *P) {
    Node *n = p_primary(P);
    for (;;) {
        if (is_op(P, "[") && !CUR.space) {
            P->L.pos++;
            Node *a = is_op(P, ":") ? NULL : p_expr(P);
            if (eat_op(P, ":")) {
                Node *s = node(N_SLICE, n->line); add(s, n); add(s, a);
                add(s, is_op(P, "]") ? NULL : p_expr(P)); n = s;
            } else n = add(add(node(N_INDEX, n->line), n), a);
            need_op(P, "]");
        } else if (is_op(P, ".") && !CUR.space && NEXT.k == TK_NAME) {
            P->L.pos++;
            Node *m = node(N_METHOD, CUR.line); m->sym = intern(CUR.s); P->L.pos++; add(m, n);
            if (eat_op(P, "(")) p_args(P, m, ")");
            n = m;
        } else if (is_op(P, "(") && !CUR.space && n->k != N_NAME && n->k != N_NUM && n->k != N_STR) {
            P->L.pos++;
            Node *c = node(N_CALL, n->line); add(c, n); p_args(P, c, ")"); c->sym = NULL; n = c;
        } else return n;
    }
}
static Node *bin(const char *op, Node *a, Node *b) {
    Node *n = node(N_BIN, a->line); snprintf(n->op, sizeof n->op, "%s", op); add(n, a); add(n, b); return n;
}
static Node *p_power(Parser *P) {
    Node *n = p_postfix(P);
    if (eat_op(P, "**")) n = bin("**", n, p_unary(P));
    return n;
}
static Node *p_unary(Parser *P) {
    int line = CUR.line;
    if (eat_op(P, "-")) return add(node(N_NEG, line), p_unary(P));
    if (eat_op(P, "+")) return p_unary(P);
    if (eat_kw(P, "not") || eat_op(P, "!")) return add(node(N_NOT, line), p_unary(P));
    return p_power(P);
}
static Node *p_mul(Parser *P) {
    Node *n = p_unary(P);
    while (is_op(P, "*") || is_op(P, "/") || is_op(P, "%") || is_op(P, "//")) { char *o = CUR.s; P->L.pos++; n = bin(o, n, p_unary(P)); }
    return n;
}
static Node *p_add(Parser *P) {
    Node *n = p_mul(P);
    while (is_op(P, "+") || is_op(P, "-")) { char *o = CUR.s; P->L.pos++; n = bin(o, n, p_mul(P)); }
    return n;
}
static Node *p_cmp(Parser *P) {
    if (is_kw(P, "not")) { int line = CUR.line; P->L.pos++; return add(node(N_NOT, line), p_cmp(P)); }
    Node *n = p_add(P);
    for (;;) {
        if (is_op(P, "==") || is_op(P, "!=") || is_op(P, "<") || is_op(P, ">") || is_op(P, "<=") || is_op(P, ">=")) {
            char *o = CUR.s; P->L.pos++; n = bin(o, n, p_add(P));
        } else if (eat_kw(P, "in")) n = bin("in", n, p_add(P));
        else if (is_kw(P, "not") && NEXT.k == TK_NAME && !strcmp(NEXT.s, "in")) {
            P->L.pos += 2; n = add(node(N_NOT, n->line), bin("in", n, p_add(P)));
        } else return n;
    }
}
static Node *p_and(Parser *P) {
    Node *n = p_cmp(P);
    while (eat_kw(P, "and") || eat_op(P, "&&")) n = add(add(node(N_AND, n->line), n), p_cmp(P));
    return n;
}
static Node *p_or(Parser *P) {
    Node *n = p_and(P);
    while (eat_kw(P, "or") || eat_op(P, "||")) n = add(add(node(N_OR, n->line), n), p_and(P));
    return n;
}
static Node *p_expr(Parser *P) {
    Node *n = p_or(P);
    if (is_kw(P, "if")) {              /* a if cond else b */
        int save = P->L.pos; P->L.pos++;
        Node *c = p_or(P);
        if (eat_kw(P, "else")) { Node *r = node(N_COND, n->line); add(r, c); add(r, n); add(r, p_expr(P)); return r; }
        P->L.pos = save;
    }
    return n;
}
static Node *p_fstring(const char *s, int line) {
    Node *n = node(N_FSTR, line); Buf lit = {0};
    while (*s) {
        if ((s[0] == '{' && s[1] == '{') || (s[0] == '}' && s[1] == '}')) { buf_add(&lit, s, 1); s += 2; continue; }
        if (*s == '{') {
            const char *e = ++s; int d = 0; char q = 0;
            for (; *e; e++) {
                if (q) { if (*e == q) q = 0; continue; }
                if (*e == '"' || *e == '\'') q = *e;
                else if (*e == '{' || *e == '[' || *e == '(') d++;
                else if (*e == '}' && !d) break;
                else if (*e == '}' || *e == ']' || *e == ')') d--;
            }
            if (!*e) { g_line = line; rt_error("unclosed '{' in f-string"); }
            if (lit.n) { Node *l = node(N_STR, line); l->val = const_str(lit.p, lit.n); add(n, l); lit.n = 0; }
            char *code = (char *)calloc(1, (size_t)(e - s) + 1); memcpy(code, s, (size_t)(e - s));
            Parser sub = {0}; lex(code, &sub.L, line); add(n, p_expr(&sub)); free(code);
            s = e + 1; continue;
        }
        buf_add(&lit, s++, 1);
    }
    if (lit.n) { Node *l = node(N_STR, line); l->val = const_str(lit.p, lit.n); add(n, l); }
    free(lit.p);
    return n;
}

static Node *p_stmt(Parser *P);
static void skip_nl(Parser *P) { while (CUR.k == TK_NL) P->L.pos++; }

/* A block ends at `end`/`elif`/`else`/`except`, or, when its body is indented, at a dedent. */
static Node *p_block(Parser *P, int head_indent) {
    Node *b = node(N_BLOCK, CUR.line);
    eat_op(P, ":");
    if (CUR.k != TK_NL && CUR.k != TK_EOF) { add(b, p_stmt(P)); return b; }   /* one-liner */
    skip_nl(P);
    int indented = CUR.indent > head_indent;
    for (;;) {
        skip_nl(P);
        if (CUR.k == TK_EOF) break;
        if (is_kw(P, "end")) { if (!indented || CUR.indent >= head_indent) P->L.pos++; break; }
        if (is_kw(P, "elif") || is_kw(P, "else") || is_kw(P, "except")) break;
        if (indented && CUR.indent <= head_indent) break;
        add(b, p_stmt(P));
    }
    return b;
}
/* Is there an elif/else/except belonging to the statement that started at this indent? */
static int clause(Parser *P, const char *w, int indented_head) {
    int save = P->L.pos; skip_nl(P);
    if (is_kw(P, w) && CUR.indent == indented_head) { P->L.pos++; return 1; }
    if (is_kw(P, w) && CUR.indent > indented_head) { P->L.pos++; return 1; }
    P->L.pos = save; return 0;
}
static Node *p_simple_end(Parser *P, Node *n) { return n; (void)P; }

static Node *p_stmt(Parser *P) {
    skip_nl(P);
    int line = CUR.line, ind = CUR.indent; Node *n;
    if (eat_kw(P, "pin") || eat_kw(P, "print")) {
        n = node(N_PRINT, line);
        while (!line_ends(P)) { add(n, p_expr(P)); if (!eat_op(P, ",")) break; }
        return n;
    }
    if (eat_kw(P, "if")) {
        n = node(N_IF, line); add(n, p_expr(P)); add(n, p_block(P, ind));
        for (;;) {
            if (clause(P, "elif", ind)) { add(n, p_expr(P)); add(n, p_block(P, ind)); continue; }
            if (clause(P, "else", ind)) add(n, p_block(P, ind));
            return n;
        }
    }
    if (eat_kw(P, "while")) { n = node(N_WHILE, line); add(n, p_expr(P)); add(n, p_block(P, ind)); return n; }
    if (eat_kw(P, "for")) {
        n = node(N_FOR, line);
        do {
            if (CUR.k != TK_NAME) perr(P, "expected loop variable");
            n->params = (Sym **)realloc(n->params, (size_t)(n->nparams + 1) * sizeof(Sym *));
            n->params[n->nparams++] = intern(CUR.s); P->L.pos++;
        } while (eat_op(P, ","));
        if (!eat_kw(P, "in")) perr(P, "expected 'in'");
        add(n, p_expr(P)); add(n, p_block(P, ind)); return n;
    }
    if (is_kw(P, "def") || is_kw(P, "mod")) {
        P->L.pos++;
        if (CUR.k == TK_STR) { n = node(N_RUNFILE, line); n->val = const_str(CUR.s, CUR.len); P->L.pos++; return n; }
        if (CUR.k != TK_NAME) perr(P, "expected function name");
        n = node(N_DEF, line); n->sym = intern(CUR.s); P->L.pos++;
        if (eat_op(P, "(")) {
            while (CUR.k == TK_NAME) {
                n->params = (Sym **)realloc(n->params, (size_t)(n->nparams + 1) * sizeof(Sym *));
                n->params[n->nparams++] = intern(CUR.s); P->L.pos++;
                add(n, eat_op(P, "=") ? p_expr(P) : NULL);
                if (!eat_op(P, ",")) break;
            }
            need_op(P, ")");
        }
        add(n, p_block(P, ind)); return n;
    }
    if (eat_kw(P, "try")) {
        n = node(N_TRY, line); add(n, p_block(P, ind));
        if (clause(P, "except", ind)) {
            if (CUR.k == TK_NAME) { n->sym = intern(CUR.s); P->L.pos++; if (eat_kw(P, "as") && CUR.k == TK_NAME) { n->sym = intern(CUR.s); P->L.pos++; } }
            add(n, p_block(P, ind));
        }
        return n;
    }
    if (eat_kw(P, "break")) return node(N_BREAK, line);
    if (eat_kw(P, "cont") || eat_kw(P, "continue")) return node(N_CONT, line);
    if (eat_kw(P, "pass")) return node(N_PASS, line);
    if (eat_kw(P, "ret") || eat_kw(P, "return")) {
        n = node(N_RET, line);
        if (!line_ends(P)) add(n, p_expr(P));
        return n;
    }
    if (eat_kw(P, "raise")) { n = node(N_RAISE, line); add(n, p_expr(P)); return n; }
    if (eat_kw(P, "global")) {
        n = node(N_GLOBAL, line);
        while (CUR.k == TK_NAME) {
            n->params = (Sym **)realloc(n->params, (size_t)(n->nparams + 1) * sizeof(Sym *));
            n->params[n->nparams++] = intern(CUR.s); P->L.pos++; eat_op(P, ",");
        }
        return n;
    }
    if (eat_kw(P, "import")) {
        if (CUR.k != TK_NAME && CUR.k != TK_STR) perr(P, "expected package name");
        n = node(N_IMPORT, line); n->val = const_str(CUR.s, strlen(CUR.s)); P->L.pos++; return n;
    }
    if (CUR.k == TK_NAME) {
        int mn, mx, fl, bi = bi_lookup(CUR.s, &mn, &mx, &fl);
        Tok *nx = &NEXT;
        int assigns = nx->k == TK_OP && (!strcmp(nx->s, "=") || (strlen(nx->s) > 1 && nx->s[strlen(nx->s) - 1] == '=' && !strchr("=!<>", nx->s[0])));
        int called = nx->k == TK_OP && !strcmp(nx->s, "(") && !nx->space;
        if (bi >= 0 && (fl & BI_COMMAND) && !(fl & BI_VALUE) && !assigns && !called) {
            P->L.pos++;
            return p_simple_end(P, p_command(P, bi, mx, fl, line));
        }
    }
    Node *lhs = p_expr(P);
    if (CUR.k == TK_OP) {
        char *o = CUR.s; size_t l = strlen(o);
        int aug = l > 1 && o[l - 1] == '=' && !strchr("=!<>", o[0]);
        if (!strcmp(o, "=") || aug || (!strcmp(o, "**=")) ) {
            P->L.pos++;
            if (lhs->k != N_NAME && lhs->k != N_INDEX && lhs->k != N_TUPLE) perr(P, "cannot assign to this");
            n = node(N_ASSIGN, line); add(n, lhs);
            Node *rhs = p_expr(P);
            if (is_op(P, ",")) { Node *tp = add(node(N_TUPLE, line), rhs); while (eat_op(P, ",")) add(tp, p_expr(P)); rhs = tp; }
            if (aug) { snprintf(n->op, sizeof n->op, "%.*s", (int)l - 1, o); }
            add(n, rhs); return n;
        }
        if (!strcmp(o, ",") ) {                    /* a, b = b, a */
            Node *tp = add(node(N_TUPLE, line), lhs);
            while (eat_op(P, ",")) add(tp, p_expr(P));
            need_op(P, "=");
            n = add(node(N_ASSIGN, line), tp);
            Node *rhs = p_expr(P);
            if (is_op(P, ",")) { Node *r = add(node(N_TUPLE, line), rhs); while (eat_op(P, ",")) add(r, p_expr(P)); rhs = r; }
            add(n, rhs); return n;
        }
    }
    return add(node(N_EXPR, line), lhs);
}
static Node *parse_program(const char *src) {
    Parser P0 = {0}, *P = &P0;
    lex(src, &P->L, 1);
    Node *b = node(N_BLOCK, 1);
    for (;;) {
        skip_nl(P);
        if (CUR.k == TK_EOF) break;
        if (is_kw(P, "end")) { P->L.pos++; continue; }
        add(b, p_stmt(P));
    }
    return b;
}

/* ---------------------------------------------------------------- conversions */
static void val_to_buf(Buf *b, Value v, int quote, int depth) {
    switch (v.t) {
    case V_NIL: buf_str(b, "None"); break;
    case V_INT: buf_fmt(b, "%lld", (long long)v.u.i); break;
    case V_FLT: {
        char t[64]; snprintf(t, sizeof t, "%.15g", v.u.f);
        buf_str(b, t); if (!strpbrk(t, ".eni")) buf_str(b, ".0"); break; }
    case V_STR: if (quote) buf_json_str(b, v.u.o->s); else buf_add(b, v.u.o->s, v.u.o->n); break;
    case V_LIST:
        if (depth > 20) { buf_str(b, "[...]"); break; }
        buf_str(b, "[");
        for (size_t i = 0; i < v.u.o->n; i++) { if (i) buf_str(b, ", "); val_to_buf(b, v.u.o->items[i], 1, depth + 1); }
        buf_str(b, "]"); break;
    case V_DICT:
        if (depth > 20) { buf_str(b, "{...}"); break; }
        buf_str(b, "{");
        for (size_t i = 0; i < v.u.o->n; i++) {
            if (i) buf_str(b, ", ");
            val_to_buf(b, v.u.o->keys[i], 1, depth + 1); buf_str(b, ": "); val_to_buf(b, v.u.o->items[i], 1, depth + 1);
        }
        buf_str(b, "}"); break;
    case V_FUNC: buf_fmt(b, "<function %s>", v.u.fn->sym->name); break;
    }
}
static Value to_str(Value v) {
    if (v.t == V_STR) return v;
    Buf b = {0}; buf_add(&b, "", 0); val_to_buf(&b, v, 0, 0);
    Value r = V_STRN_(b.p, b.n); free(b.p); return r;
}
static const char *cstr(Value v) { return to_str(v).u.o->s; }
static int64_t to_int(Value v) {
    if (v.t == V_INT) return v.u.i;
    if (v.t == V_FLT) return isfinite(v.u.f) ? (int64_t)v.u.f : 0;
    if (v.t == V_STR) return strtoll(v.u.o->s, NULL, 10);
    return 0;
}
static double to_flt(Value v) {
    if (v.t == V_FLT) return v.u.f;
    if (v.t == V_STR) return strtod(v.u.o->s, NULL);
    return (double)to_int(v);
}
static int truthy(Value v) {
    switch (v.t) {
    case V_NIL: return 0;
    case V_INT: return v.u.i != 0;
    case V_FLT: return v.u.f != 0;
    case V_FUNC: return 1;
    default: return v.u.o->n != 0;
    }
}
static int val_eq(Value a, Value b) {
    if ((a.t == V_INT || a.t == V_FLT) && (b.t == V_INT || b.t == V_FLT))
        return a.t == V_INT && b.t == V_INT ? a.u.i == b.u.i : to_flt(a) == to_flt(b);
    if (a.t != b.t) return 0;
    if (a.t == V_NIL) return 1;
    if (a.t == V_FUNC) return a.u.fn == b.u.fn;
    if (a.t == V_STR) return a.u.o->n == b.u.o->n && !memcmp(a.u.o->s, b.u.o->s, a.u.o->n);
    if (a.u.o->n != b.u.o->n) return 0;
    for (size_t i = 0; i < a.u.o->n; i++) {
        if (a.t == V_LIST) { if (!val_eq(a.u.o->items[i], b.u.o->items[i])) return 0; }
        else { long j = dict_find(b.u.o, a.u.o->keys[i]); if (j < 0 || !val_eq(a.u.o->items[i], b.u.o->items[j])) return 0; }
    }
    return 1;
}
static int val_cmp(Value a, Value b) {
    if (a.t == V_STR && b.t == V_STR) return strcmp(a.u.o->s, b.u.o->s);
    if ((a.t == V_INT || a.t == V_FLT) && (b.t == V_INT || b.t == V_FLT)) {
        if (a.t == V_INT && b.t == V_INT) return a.u.i < b.u.i ? -1 : a.u.i > b.u.i;
        double x = to_flt(a), y = to_flt(b); return x < y ? -1 : x > y;
    }
    if (a.t == V_LIST && b.t == V_LIST) {
        for (size_t i = 0; i < a.u.o->n && i < b.u.o->n; i++) { int c = val_cmp(a.u.o->items[i], b.u.o->items[i]); if (c) return c; }
        return a.u.o->n < b.u.o->n ? -1 : a.u.o->n > b.u.o->n;
    }
    if (a.t == V_NIL || b.t == V_NIL) return (a.t != V_NIL) - (b.t != V_NIL);
    rt_error("cannot compare these two values");
    return 0;
}

/* ---------------------------------------------------------------- evaluator */
typedef enum { FL_OK, FL_BREAK, FL_CONT, FL_RET } Flow;
static Value eval(Node *n);
static Flow exec(Node *n, Value *ret);
static Value builtin_call(int id, Value *a, int n);
static Value method_call(Value self, const char *name, Value *a, int n);
static void import_package(const char *name);
static void run_path(const char *path);

static Local *local_find(Sym *s) {
    if (!g_scope) return NULL;
    for (int i = 0; i < g_scope->n; i++) if (g_scope->v[i].sym == s) return &g_scope->v[i];
    return NULL;
}
static void set_var(Sym *s, Value v) {
    if (g_scope) {
        for (int i = 0; i < g_scope->nglobals; i++) if (g_scope->globals[i] == s) { s->global = v; s->defined = 1; return; }
        Local *l = local_find(s);
        if (l) { l->v = v; return; }
        if (g_scope->n == g_scope->cap) { g_scope->cap = g_scope->cap ? g_scope->cap * 2 : 8; g_scope->v = (Local *)realloc(g_scope->v, (size_t)g_scope->cap * sizeof(Local)); }
        g_scope->v[g_scope->n].sym = s; g_scope->v[g_scope->n++].v = v;
    } else { s->global = v; s->defined = 1; }
}
static Value get_var(Sym *s) {
    Local *l = local_find(s);
    if (l) return l->v;
    if (s->defined) return s->global;
    if (s->func) { Value v; v.t = V_FUNC; v.u.fn = s->func; return v; }
    int mn, mx, fl, bi = bi_lookup(s->name, &mn, &mx, &fl);
    if (bi >= 0 && mn == 0 && (fl & BI_COMMAND)) return builtin_call(bi, NULL, 0);
    rt_error("name '%s' is not defined", s->name);
    return V_NIL_();
}
static Value call_func(Node *fn, Value *a, int n) {
    if (n > fn->nparams) rt_error("%s() takes %d argument(s), got %d", fn->sym->name, fn->nparams, n);
    if (++g_depth > 2000) rt_error("maximum recursion depth reached");
    Scope sc = {0}; sc.up = g_scope;
    Value def[64];
    for (int i = n; i < fn->nparams && i < 64; i++) def[i] = fn->kid[i] ? eval(fn->kid[i]) : V_NIL_();
    g_scope = &sc;
    for (int i = 0; i < fn->nparams; i++) set_var(fn->params[i], i < n ? a[i] : def[i]);
    Value ret = V_NIL_(); const char *pf = g_file; int pl = g_line;
    exec(fn->kid[fn->nkid - 1], &ret);
    g_file = pf; g_line = pl; g_scope = sc.up; g_depth--;
    free(sc.v); free(sc.globals);
    protect(ret);
    return ret;
}
static int64_t norm_index(Value i, size_t n) {
    int64_t k = to_int(i);
    if (k < 0) k += (int64_t)n;
    if (k < 0 || k >= (int64_t)n) rt_error("index %lld out of range (length %zu)", (long long)to_int(i), n);
    return k;
}
static Value binop(const char *op, Value a, Value b) {
    if (op[0] == '=' && op[1] == '=') return V_INT_(val_eq(a, b));
    if (op[0] == '!') return V_INT_(!val_eq(a, b));
    if (op[0] == '<') return V_INT_(op[1] ? val_cmp(a, b) <= 0 : val_cmp(a, b) < 0);
    if (op[0] == '>') return V_INT_(op[1] ? val_cmp(a, b) >= 0 : val_cmp(a, b) > 0);
    if (op[0] == 'i') {
        if (b.t == V_STR) return V_INT_(strstr(b.u.o->s, cstr(a)) != NULL);
        if (b.t == V_DICT) return V_INT_(dict_find(b.u.o, a) >= 0);
        if (b.t == V_LIST) { for (size_t i = 0; i < b.u.o->n; i++) if (val_eq(a, b.u.o->items[i])) return V_INT_(1); return V_INT_(0); }
        rt_error("'in' needs a string, list or dict");
    }
    if (op[0] == '+') {
        if (a.t == V_LIST && b.t == V_LIST) {
            Value r = V_LIST_();
            for (size_t i = 0; i < a.u.o->n; i++) list_push(r, a.u.o->items[i]);
            for (size_t i = 0; i < b.u.o->n; i++) list_push(r, b.u.o->items[i]);
            return r;
        }
        if (a.t == V_STR || b.t == V_STR) {
            Value x = to_str(a), y = to_str(b);
            Value r = V_STRN_(x.u.o->s, x.u.o->n);
            r.u.o->s = (char *)realloc(r.u.o->s, x.u.o->n + y.u.o->n + 1);
            memcpy(r.u.o->s + x.u.o->n, y.u.o->s, y.u.o->n + 1);
            r.u.o->n += y.u.o->n; g_alloc_bytes += y.u.o->n;
            return r;
        }
    }
    if (op[0] == '*' && !op[1] && (a.t == V_STR || a.t == V_LIST) && b.t == V_INT) {
        int64_t k = b.u.i < 0 ? 0 : b.u.i;
        if (a.u.o->n && (uint64_t)k > (64u << 20) / a.u.o->n) rt_error("repeat result is too large");
        if (a.t == V_LIST) { Value r = V_LIST_(); while (k--) for (size_t i = 0; i < a.u.o->n; i++) list_push(r, a.u.o->items[i]); return r; }
        Buf s = {0}; buf_add(&s, "", 0); while (k--) buf_add(&s, a.u.o->s, a.u.o->n);
        Value r = V_STRN_(s.p, s.n); free(s.p); return r;
    }
    if (a.t > V_STR || b.t > V_STR || a.t == V_NIL || b.t == V_NIL) rt_error("unsupported operand for '%s'", op);
    if (a.t == V_STR) a = V_INT_(to_int(a));
    if (b.t == V_STR) b = V_INT_(to_int(b));
    if (a.t == V_FLT || b.t == V_FLT) {
        double x = to_flt(a), y = to_flt(b);
        if (op[0] == '+') return V_FLT_(x + y);
        if (op[0] == '-') return V_FLT_(x - y);
        if (op[0] == '*') return V_FLT_(op[1] ? pow(x, y) : x * y);
        if (y == 0) rt_error("division by zero");
        if (op[0] == '/') return V_FLT_(op[1] ? floor(x / y) : x / y);
        return V_FLT_(fmod(x, y));
    }
    uint64_t x = (uint64_t)a.u.i, y = (uint64_t)b.u.i;
    if (op[0] == '+') return V_INT_((int64_t)(x + y));
    if (op[0] == '-') return V_INT_((int64_t)(x - y));
    if (op[0] == '*') {
        if (!op[1]) return V_INT_((int64_t)(x * y));
        if (b.u.i < 0) return V_FLT_(pow((double)a.u.i, (double)b.u.i));
        uint64_t r = 1; while (y) { if (y & 1) r *= x; x *= x; y >>= 1; }
        return V_INT_((int64_t)r);
    }
    if (b.u.i == 0) rt_error("division by zero");
    if (b.u.i == -1) return V_INT_(op[0] == '%' ? 0 : (int64_t)(0 - x));
    return V_INT_(op[0] == '%' ? a.u.i % b.u.i : a.u.i / b.u.i);
}
static Value eval(Node *n) {
    g_line = n->line; g_file = n->file;
    switch (n->k) {
    case N_NUM: case N_FNUM: case N_STR: return n->val;
    case N_NAME: return get_var(n->sym);
    case N_LIST: case N_TUPLE: { Value l = V_LIST_(); for (int i = 0; i < n->nkid; i++) list_push(l, eval(n->kid[i])); return l; }
    case N_DICT: { Value d = V_DICT_(); for (int i = 0; i + 1 < n->nkid; i += 2) { Value k = eval(n->kid[i]); dict_set(d, k, eval(n->kid[i + 1])); } return d; }
    case N_BIN: { Value a = eval(n->kid[0]); Value b = eval(n->kid[1]); g_line = n->line; return binop(n->op, a, b); }
    case N_AND: return V_INT_(truthy(eval(n->kid[0])) && truthy(eval(n->kid[1])));
    case N_OR: {
        Value a = eval(n->kid[0]);
        if (a.t == V_INT) return V_INT_(a.u.i || truthy(eval(n->kid[1])));
        return truthy(a) ? a : eval(n->kid[1]);
    }
    case N_NOT: return V_INT_(!truthy(eval(n->kid[0])));
    case N_NEG: { Value a = eval(n->kid[0]); return a.t == V_FLT ? V_FLT_(-a.u.f) : V_INT_((int64_t)(0 - (uint64_t)to_int(a))); }
    case N_COND: return truthy(eval(n->kid[0])) ? eval(n->kid[1]) : eval(n->kid[2]);
    case N_FSTR: {
        Buf b = {0}; buf_add(&b, "", 0);
        for (int i = 0; i < n->nkid; i++) val_to_buf(&b, eval(n->kid[i]), 0, 0);
        Value r = V_STRN_(b.p, b.n); free(b.p); return r; }
    case N_CALL: {
        Value a[64]; Node *fn = NULL; int first = 0;
        if (!n->sym) { Value f = eval(n->kid[0]); if (f.t != V_FUNC) rt_error("value is not callable"); fn = f.u.fn; first = 1; }
        else {
            Local *l = local_find(n->sym);
            if (l && l->v.t == V_FUNC) fn = l->v.u.fn;
            else if (n->sym->func) fn = n->sym->func;
            else if (n->sym->defined && n->sym->global.t == V_FUNC) fn = n->sym->global.u.fn;
        }
        int argc = n->nkid - first;
        if (argc > 64) rt_error("too many arguments");
        for (int i = 0; i < argc; i++) a[i] = eval(n->kid[first + i]);
        g_line = n->line; g_file = n->file;
        if (fn) return call_func(fn, a, argc);
        int mn, mx, fl, bi = bi_lookup(n->sym->name, &mn, &mx, &fl);
        if (bi < 0) rt_error("function '%s' is not defined", n->sym->name);
        if (argc < mn || argc > mx) rt_error("%s() expects %d..%d argument(s), got %d", n->sym->name, mn, mx, argc);
        return builtin_call(bi, a, argc);
    }
    case N_BUILTIN: {
        Value a[16]; int mn, mx, fl; (void)bi_lookup(NULL, &mn, &mx, &fl);
        for (int i = 0; i < n->nkid; i++) a[i] = eval(n->kid[i]);
        g_line = n->line; g_file = n->file;
        return builtin_call((int)n->val.u.i, a, n->nkid);
    }
    case N_METHOD: {
        Value self = eval(n->kid[0]), a[16]; int c = n->nkid - 1;
        if (c > 16) rt_error("too many arguments");
        for (int i = 0; i < c; i++) a[i] = eval(n->kid[i + 1]);
        g_line = n->line; g_file = n->file;
        return method_call(self, n->sym->name, a, c);
    }
    case N_INDEX: {
        Value c = eval(n->kid[0]), i = eval(n->kid[1]);
        if (c.t == V_LIST) return c.u.o->items[norm_index(i, c.u.o->n)];
        if (c.t == V_STR) return V_STRN_(c.u.o->s + norm_index(i, c.u.o->n), 1);
        if (c.t == V_DICT) { long k = dict_find(c.u.o, i); if (k < 0) rt_error("key '%s' not found", cstr(i)); return c.u.o->items[k]; }
        rt_error("this value cannot be indexed");
        break; }
    case N_SLICE: {
        Value c = eval(n->kid[0]);
        if (c.t != V_LIST && c.t != V_STR) rt_error("only lists and strings can be sliced");
        int64_t len = (int64_t)c.u.o->n;
        int64_t s = n->kid[1] ? to_int(eval(n->kid[1])) : 0, e = n->kid[2] ? to_int(eval(n->kid[2])) : len;
        if (s < 0) s += len; if (e < 0) e += len;
        if (s < 0) s = 0; if (e > len) e = len; if (e < s) e = s; if (s > len) s = e = len;
        if (c.t == V_STR) return V_STRN_(c.u.o->s + s, (size_t)(e - s));
        Value r = V_LIST_(); for (int64_t i = s; i < e; i++) list_push(r, c.u.o->items[i]); return r; }
    default: rt_error("internal: not an expression");
    }
    return V_NIL_();
}
static void assign(Node *t, Value v) {
    if (t->k == N_NAME) set_var(t->sym, v);
    else if (t->k == N_TUPLE) {
        if (v.t != V_LIST || (int)v.u.o->n != t->nkid) rt_error("cannot unpack: expected %d values", t->nkid);
        for (int i = 0; i < t->nkid; i++) assign(t->kid[i], v.u.o->items[i]);
    } else {
        Value c = eval(t->kid[0]), i = eval(t->kid[1]);
        if (c.t == V_LIST) c.u.o->items[norm_index(i, c.u.o->n)] = v;
        else if (c.t == V_DICT) dict_set(c, i, v);
        else rt_error("this value does not support item assignment");
    }
}
static Flow exec(Node *n, Value *ret) {
    if (n->k == N_BLOCK) {
        for (int i = 0; i < n->nkid; i++) {
            size_t mark = g_arena_n;
            Flow f = exec(n->kid[i], ret);
            g_arena_n = mark;
            if (f == FL_RET) protect(*ret);
            if (f != FL_OK) return f;
            if (g_alloc_bytes > g_gc_limit) gc_run();
        }
        return FL_OK;
    }
    g_line = n->line; g_file = n->file;
    switch (n->k) {
    case N_EXPR: eval(n->kid[0]); return FL_OK;
    case N_PRINT: {
        Buf b = {0}; buf_add(&b, "", 0);
        Node **k = n->kid; int c = n->nkid;
        if (c == 1 && k[0]->k == N_TUPLE) { c = k[0]->nkid; k = k[0]->kid; }
        for (int i = 0; i < c; i++) { Value v = eval(k[i]); if (i) buf_str(&b, " "); val_to_buf(&b, v, 0, 0); }
        fwrite(b.p, 1, b.n, stdout); putchar('\n'); fflush(stdout); free(b.p); return FL_OK; }
    case N_ASSIGN: {
        Value v = eval(n->kid[1]);
        if (n->op[0]) { Value old = eval(n->kid[0]); v = binop(n->op, old, v); }
        assign(n->kid[0], v); return FL_OK; }
    case N_IF: {
        int i = 0;
        for (; i + 1 < n->nkid; i += 2) if (truthy(eval(n->kid[i]))) return exec(n->kid[i + 1], ret);
        return i < n->nkid ? exec(n->kid[i], ret) : FL_OK; }
    case N_WHILE:
        for (;;) {
            size_t mark = g_arena_n;
            int go = truthy(eval(n->kid[0]));
            g_arena_n = mark;
            if (!go) break;
            Flow f = exec(n->kid[1], ret);
            if (f == FL_BREAK) break;
            if (f == FL_RET) return f;
            if (g_alloc_bytes > g_gc_limit) gc_run();
        }
        return FL_OK;
    case N_FOR: {
        Value it = eval(n->kid[0]);
        if (it.t != V_LIST && it.t != V_STR && it.t != V_DICT) rt_error("for: value is not iterable");
        for (size_t i = 0; i < it.u.o->n; i++) {
            size_t mark = g_arena_n;
            Value v = it.t == V_LIST ? it.u.o->items[i] : it.t == V_DICT ? it.u.o->keys[i] : V_STRN_(it.u.o->s + i, 1);
            if (n->nparams == 1) set_var(n->params[0], v);
            else {
                if (v.t != V_LIST || (int)v.u.o->n != n->nparams) rt_error("for: cannot unpack into %d variables", n->nparams);
                for (int k = 0; k < n->nparams; k++) set_var(n->params[k], v.u.o->items[k]);
            }
            Flow f = exec(n->kid[1], ret);
            g_arena_n = mark;
            if (f == FL_RET) { protect(*ret); return f; }
            if (f == FL_BREAK) break;
            if (g_alloc_bytes > g_gc_limit) gc_run();
        }
        return FL_OK; }
    case N_BREAK: return FL_BREAK;
    case N_CONT: return FL_CONT;
    case N_RET: *ret = n->nkid ? eval(n->kid[0]) : V_NIL_(); return FL_RET;
    case N_DEF: n->sym->func = n; return FL_OK;
    case N_IMPORT: import_package(n->val.u.o->s); return FL_OK;
    case N_RUNFILE: run_path(n->val.u.o->s); return FL_OK;
    case N_RAISE: { Value v = eval(n->kid[0]); rt_error("%s", cstr(v)); } return FL_OK;
    case N_GLOBAL:
        if (g_scope) {
            g_scope->globals = (Sym **)realloc(g_scope->globals, (size_t)(g_scope->nglobals + n->nparams) * sizeof(Sym *));
            for (int i = 0; i < n->nparams; i++) g_scope->globals[g_scope->nglobals++] = n->params[i];
        }
        return FL_OK;
    case N_TRY: {
        jmp_buf jb, *prev = g_catch; Scope *volatile sc = g_scope; volatile size_t mark = g_arena_n; volatile int depth = g_depth;
        if (setjmp(jb) == 0) {
            g_catch = &jb;
            Flow f = exec(n->kid[0], ret);
            g_catch = prev; return f;
        }
        g_catch = prev; g_scope = sc; g_arena_n = mark; g_depth = depth;
        if (n->sym) set_var(n->sym, V_STR_(g_errmsg));
        return n->nkid > 1 ? exec(n->kid[1], ret) : FL_OK; }
    case N_PASS: return FL_OK;
    default: eval(n); return FL_OK;
    }
}
static void run_source(const char *src, const char *name) {
    const char *prev = g_file; g_file = strdup(name);
    Node *prog = parse_program(src);
    Value ret = V_NIL_(); exec(prog, &ret);
    g_file = prev;
}
