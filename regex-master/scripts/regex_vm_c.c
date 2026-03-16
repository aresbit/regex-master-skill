#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_AST 2048
#define MAX_INS 4096
#define MAX_PATCH 4096
#define MAX_LIST 4096

typedef enum {
    AST_CHAR,
    AST_ANY,
    AST_CAT,
    AST_ALT,
    AST_STAR,
    AST_PLUS,
    AST_QMARK
} AstKind;

typedef struct Ast {
    AstKind kind;
    char ch;
    struct Ast *a;
    struct Ast *b;
} Ast;

static Ast ast_pool[MAX_AST];
static int ast_n = 0;

static Ast *new_ast(AstKind kind, char ch, Ast *a, Ast *b) {
    if (ast_n >= MAX_AST) {
        fprintf(stderr, "AST overflow\n");
        exit(1);
    }
    Ast *n = &ast_pool[ast_n++];
    n->kind = kind;
    n->ch = ch;
    n->a = a;
    n->b = b;
    return n;
}

typedef struct {
    const char *s;
    int i;
    int n;
} Parser;

static int peek(Parser *p) {
    if (p->i >= p->n) return 0;
    return (unsigned char)p->s[p->i];
}

static int next(Parser *p) {
    if (p->i >= p->n) return 0;
    return (unsigned char)p->s[p->i++];
}

static bool is_atom_start(int c) {
    return c && c != ')' && c != '|';
}

static Ast *parse_expr(Parser *p);

static Ast *parse_atom(Parser *p) {
    int c = next(p);
    if (!c) {
        fprintf(stderr, "unexpected end of pattern\n");
        exit(1);
    }
    if (c == '(') {
        Ast *e = parse_expr(p);
        if (next(p) != ')') {
            fprintf(stderr, "missing ')'\n");
            exit(1);
        }
        return e;
    }
    if (c == '.') return new_ast(AST_ANY, 0, NULL, NULL);
    if (c == '\\') {
        int d = next(p);
        if (!d) {
            fprintf(stderr, "dangling escape\\\\\n");
            exit(1);
        }
        return new_ast(AST_CHAR, (char)d, NULL, NULL);
    }
    if (c == ')' || c == '|' || c == '*' || c == '+' || c == '?') {
        fprintf(stderr, "unexpected metachar '%c'\n", c);
        exit(1);
    }
    return new_ast(AST_CHAR, (char)c, NULL, NULL);
}

static Ast *parse_factor(Parser *p) {
    Ast *a = parse_atom(p);
    while (1) {
        int c = peek(p);
        if (c == '*') {
            next(p);
            a = new_ast(AST_STAR, 0, a, NULL);
        } else if (c == '+') {
            next(p);
            a = new_ast(AST_PLUS, 0, a, NULL);
        } else if (c == '?') {
            next(p);
            a = new_ast(AST_QMARK, 0, a, NULL);
        } else {
            break;
        }
    }
    return a;
}

static Ast *parse_term(Parser *p) {
    Ast *t = NULL;
    while (is_atom_start(peek(p))) {
        Ast *f = parse_factor(p);
        t = t ? new_ast(AST_CAT, 0, t, f) : f;
    }
    if (!t) return new_ast(AST_CHAR, '\0', NULL, NULL);
    return t;
}

static Ast *parse_expr(Parser *p) {
    Ast *left = parse_term(p);
    while (peek(p) == '|') {
        next(p);
        Ast *right = parse_term(p);
        left = new_ast(AST_ALT, 0, left, right);
    }
    return left;
}

static Ast *parse_regex(const char *pat) {
    Parser p = {.s = pat, .i = 0, .n = (int)strlen(pat)};
    Ast *r = parse_expr(&p);
    if (p.i != p.n) {
        fprintf(stderr, "trailing input at %d\n", p.i);
        exit(1);
    }
    return r;
}

typedef enum { I_CHAR, I_ANY, I_SPLIT, I_JMP, I_MATCH } Op;

typedef struct {
    Op op;
    char c;
    int x;
    int y;
} Ins;

static Ins prog[MAX_INS];
static int nprog = 0;

typedef struct {
    int ins;
    int field;
} Patch;

typedef struct {
    Patch v[MAX_PATCH];
    int n;
} PatchList;

typedef struct {
    int start;
    PatchList out;
} Frag;

static int emit(Op op, char c, int x, int y) {
    if (nprog >= MAX_INS) {
        fprintf(stderr, "program overflow\n");
        exit(1);
    }
    prog[nprog] = (Ins){.op = op, .c = c, .x = x, .y = y};
    return nprog++;
}

static PatchList pl_single(int ins, int field) {
    PatchList p = {.n = 1};
    p.v[0] = (Patch){.ins = ins, .field = field};
    return p;
}

static PatchList pl_cat(PatchList a, PatchList b) {
    if (a.n + b.n > MAX_PATCH) {
        fprintf(stderr, "patch list overflow\n");
        exit(1);
    }
    PatchList out = {.n = 0};
    for (int i = 0; i < a.n; i++) out.v[out.n++] = a.v[i];
    for (int i = 0; i < b.n; i++) out.v[out.n++] = b.v[i];
    return out;
}

static void patch(PatchList p, int target) {
    for (int i = 0; i < p.n; i++) {
        if (p.v[i].field == 0) prog[p.v[i].ins].x = target;
        else prog[p.v[i].ins].y = target;
    }
}

static Frag compile_ast(Ast *a) {
    switch (a->kind) {
    case AST_CHAR: {
        if (a->ch == '\0') {
            int i = emit(I_JMP, 0, -1, -1);
            return (Frag){.start = i, .out = pl_single(i, 0)};
        }
        int i = emit(I_CHAR, a->ch, -1, -1);
        return (Frag){.start = i, .out = pl_single(i, 0)};
    }
    case AST_ANY: {
        int i = emit(I_ANY, 0, -1, -1);
        return (Frag){.start = i, .out = pl_single(i, 0)};
    }
    case AST_CAT: {
        Frag l = compile_ast(a->a);
        Frag r = compile_ast(a->b);
        patch(l.out, r.start);
        return (Frag){.start = l.start, .out = r.out};
    }
    case AST_ALT: {
        Frag l = compile_ast(a->a);
        Frag r = compile_ast(a->b);
        int i = emit(I_SPLIT, 0, l.start, r.start);
        return (Frag){.start = i, .out = pl_cat(l.out, r.out)};
    }
    case AST_STAR: {
        Frag e = compile_ast(a->a);
        int i = emit(I_SPLIT, 0, e.start, -1);
        patch(e.out, i);
        return (Frag){.start = i, .out = pl_single(i, 1)};
    }
    case AST_PLUS: {
        Frag e = compile_ast(a->a);
        int i = emit(I_SPLIT, 0, e.start, -1);
        patch(e.out, i);
        return (Frag){.start = e.start, .out = pl_single(i, 1)};
    }
    case AST_QMARK: {
        Frag e = compile_ast(a->a);
        int i = emit(I_SPLIT, 0, e.start, -1);
        return (Frag){.start = i, .out = pl_cat(e.out, pl_single(i, 1))};
    }
    }
    fprintf(stderr, "unreachable\n");
    exit(1);
}

typedef struct {
    int pc[MAX_LIST];
    int n;
} List;

static void addthread(List *lst, int pc, bool *seen) {
    if (pc < 0 || pc >= nprog) return;
    if (seen[pc]) return;
    seen[pc] = true;

    Ins in = prog[pc];
    if (in.op == I_JMP) {
        addthread(lst, in.x, seen);
        return;
    }
    if (in.op == I_SPLIT) {
        addthread(lst, in.x, seen);
        addthread(lst, in.y, seen);
        return;
    }
    if (lst->n >= MAX_LIST) {
        fprintf(stderr, "thread list overflow\n");
        exit(1);
    }
    lst->pc[lst->n++] = pc;
}

static bool list_has_match(const List *lst) {
    for (int i = 0; i < lst->n; i++) {
        if (prog[lst->pc[i]].op == I_MATCH) return true;
    }
    return false;
}

static bool full_match(const char *s, int start_pc) {
    List clist = {.n = 0}, nlist = {.n = 0};
    bool seen[MAX_INS] = {0};
    addthread(&clist, start_pc, seen);

    for (int i = 0;; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\0') break;

        nlist.n = 0;
        bool next_seen[MAX_INS] = {0};

        for (int k = 0; k < clist.n; k++) {
            int pc = clist.pc[k];
            Ins in = prog[pc];
            if (in.op == I_CHAR) {
                if (c == (unsigned char)in.c) addthread(&nlist, in.x, next_seen);
            } else if (in.op == I_ANY) {
                addthread(&nlist, in.x, next_seen);
            }
        }

        clist = nlist;
    }

    return list_has_match(&clist);
}

static void dump_prog(void) {
    for (int i = 0; i < nprog; i++) {
        printf("%3d: ", i);
        switch (prog[i].op) {
        case I_CHAR:
            if (isprint((unsigned char)prog[i].c))
                printf("CHAR '%c' -> %d\n", prog[i].c, prog[i].x);
            else
                printf("CHAR 0x%02x -> %d\n", (unsigned char)prog[i].c, prog[i].x);
            break;
        case I_ANY:
            printf("ANY -> %d\n", prog[i].x);
            break;
        case I_SPLIT:
            printf("SPLIT %d, %d\n", prog[i].x, prog[i].y);
            break;
        case I_JMP:
            printf("JMP %d\n", prog[i].x);
            break;
        case I_MATCH:
            printf("MATCH\n");
            break;
        }
    }
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <regex> <text>\n", argv[0]);
        return 2;
    }

    Ast *root = parse_regex(argv[1]);
    Frag f = compile_ast(root);
    int m = emit(I_MATCH, 0, -1, -1);
    patch(f.out, m);

    dump_prog();
    printf("result: %s\n", full_match(argv[2], f.start) ? "MATCH" : "NO MATCH");
    return 0;
}
