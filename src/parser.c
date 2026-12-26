#include "parser.h"
#include "util.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Tokenizador base (mantido para testes) */
int parse_line(char *line, char *argv[], int max_args)
{
    int argc = 0;
    char *p = line;
    char quote = 0;

    while (*p) {
        while (isspace((unsigned char)*p)) p++;
        if (!*p) break;
        if (argc >= max_args - 1) break;

        char *start = p;
        char *dst = p;
        quote = 0;

        while (*p) {
            char c = *p;
            if (quote) {
                if (c == quote) { quote = 0; p++; }
                else { *dst++ = c; p++; }
            } else if (c == '\'' || c == '"') {
                quote = c; p++;
            } else if (isspace((unsigned char)c)) {
                break;
            } else {
                *dst++ = c; p++;
            }
        }
        if (quote) return -1;
        if (*p) p++;
        *dst = '\0';
        argv[argc++] = start;
    }
    argv[argc] = NULL;
    return argc;
}

/* Tokenizador que reconhece operadores.
 * CORREÇÃO: usa malloc para cada palavra, evitando destruir o operador
 * ao escrever \0 no buffer original (bug do `|` destruído). */
enum tok_kind {
    TOK_WORD, TOK_PIPE, TOK_LT, TOK_GT, TOK_GTGT, TOK_2GT
};

typedef struct {
    enum tok_kind kind;
    char         *text;   /* alocado com malloc (TOK_WORD) */
} Tok;

#define MAX_TOKS 512

static int tokenize_ops(const char *line, Tok toks[], int max_toks)
{
    int n = 0;
    const char *p = line;

    while (*p) {
        while (isspace((unsigned char)*p)) p++;
        if (!*p) break;
        if (n >= max_toks) return -1;

        if (p[0] == '>' && p[1] == '>') {
            toks[n++] = (Tok){ TOK_GTGT, NULL };
            p += 2;
            continue;
        }
        if (p[0] == '2' && p[1] == '>') {
            toks[n++] = (Tok){ TOK_2GT, NULL };
            p += 2;
            continue;
        }
        if (p[0] == '|') { toks[n++] = (Tok){ TOK_PIPE, NULL }; p++; continue; }
        if (p[0] == '<') { toks[n++] = (Tok){ TOK_LT,   NULL }; p++; continue; }
        if (p[0] == '>') { toks[n++] = (Tok){ TOK_GT,   NULL }; p++; continue; }

        /* Palavra: coleta caracteres até espaço ou operador */
        const char *start = p;
        char quote = 0;
        while (*p) {
            char c = *p;
            if (quote) {
                if (c == quote) { quote = 0; p++; }
                else { p++; }
            } else if (c == '\'' || c == '"') {
                quote = c; p++;
            } else if (isspace((unsigned char)c) ||
                       c == '|' || c == '<' || c == '>' ||
                       (c == '2' && p[1] == '>')) {
                break;
            } else {
                p++;
            }
        }
        if (quote) return -1;

        /* Copia a palavra para buffer novo */
        size_t len = (size_t)(p - start);
        char *word = malloc(len + 1);
        if (!word) return -1;
        memcpy(word, start, len);
        word[len] = '\0';

        /* Remove aspas da palavra copiada */
        char *dst = word;
        char *src = word;
        char q = 0;
        while (*src) {
            if (q) {
                if (*src == q) { q = 0; src++; }
                else { *dst++ = *src++; }
            } else if (*src == '\'' || *src == '"') {
                q = *src; src++;
            } else {
                *dst++ = *src++;
            }
        }
        *dst = '\0';

        toks[n++] = (Tok){ TOK_WORD, word };
    }
    return n;
}

void pipeline_free(Pipeline *p)
{
    if (!p) return;
    for (int i = 0; i < p->ncmds; ++i) {
        SimpleCmd *c = &p->cmds[i];
        for (int j = 0; j < c->argc; ++j)
            free(c->argv[j]);
        free(c->in_file);
        free(c->out_file);
        free(c->err_file);
    }
    free(p->cmds);
    p->cmds = NULL;
    p->ncmds = 0;
}

int pipeline_parse(char *line, Pipeline *out)
{
    Tok toks[MAX_TOKS];
    int nt = tokenize_ops(line, toks, MAX_TOKS);
    if (nt < 0) return -1;

    int npipes = 0;
    for (int i = 0; i < nt; ++i)
        if (toks[i].kind == TOK_PIPE) npipes++;

    int ncmds = npipes + 1;
    SimpleCmd *cmds = calloc((size_t)ncmds, sizeof(*cmds));
    if (!cmds) {
        for (int k = 0; k < nt; ++k) free(toks[k].text);
        return -1;
    }

    int ci = 0, i = 0, rc = 0;

    while (i < nt) {
        if (toks[i].kind == TOK_PIPE) {
            if (cmds[ci].argc == 0) { rc = -1; break; }
            ci++; i++;
            continue;
        }

        SimpleCmd *c = &cmds[ci];

        if (toks[i].kind == TOK_LT) {
            if (i + 1 >= nt || toks[i + 1].kind != TOK_WORD) { rc = -1; break; }
            c->in_file = xstrdup(toks[i + 1].text);
            i += 2;
            continue;
        }
        if (toks[i].kind == TOK_GT || toks[i].kind == TOK_GTGT) {
            if (i + 1 >= nt || toks[i + 1].kind != TOK_WORD) { rc = -1; break; }
            c->out_file = xstrdup(toks[i + 1].text);
            c->out_append = (toks[i].kind == TOK_GTGT);
            i += 2;
            continue;
        }
        if (toks[i].kind == TOK_2GT) {
            if (i + 1 >= nt || toks[i + 1].kind != TOK_WORD) { rc = -1; break; }
            c->err_file = xstrdup(toks[i + 1].text);
            i += 2;
            continue;
        }
        if (toks[i].kind == TOK_WORD) {
            if (c->argc >= 255) { rc = -1; break; }
            c->argv[c->argc++] = xstrdup(toks[i].text);
            c->argv[c->argc] = NULL;
            i++;
            continue;
        }
        rc = -1; break;
    }

    if (rc == 0 && cmds[ci].argc == 0) rc = -1;

    /* Libera tokens (words copiadas) */
    for (int k = 0; k < nt; ++k)
        free(toks[k].text);

    if (rc != 0) {
        for (int k = 0; k < ncmds; ++k) {
            for (int j = 0; j < cmds[k].argc; ++j) free(cmds[k].argv[j]);
            free(cmds[k].in_file);
            free(cmds[k].out_file);
            free(cmds[k].err_file);
        }
        free(cmds);
        return -1;
    }

    out->cmds = cmds;
    out->ncmds = ncmds;
    return 0;
}
