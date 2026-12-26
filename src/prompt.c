#include "prompt.h"
#include "theme.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pwd.h>

/* Abrevia caminho estilo fish:
 *   /home/user/proj/src  →  ~/p/s
 *   /usr/local/bin       →  /u/l/bin
 *   /                    →  /
 *
 * Último componente é mantido completo; os anteriores viram 1 caractere.
 * Home é substituído por ~. */
static void shorten_path(const char *cwd, const char *home,
                         char *out, size_t out_size)
{
    char buf[4096];

    /* 1. Substitui home por ~ */
    if (home && home[0] && strncmp(cwd, home, strlen(home)) == 0 &&
        (cwd[strlen(home)] == '/' || cwd[strlen(home)] == '\0')) {
        snprintf(buf, sizeof(buf), "~%s", cwd + strlen(home));
    } else {
        snprintf(buf, sizeof(buf), "%s", cwd);
    }

    /* 2. Se já é só ~ ou /, não abrevia */
    if (strcmp(buf, "~") == 0 || strcmp(buf, "/") == 0) {
        snprintf(out, out_size, "%s", buf);
        return;
    }

    /* 3. Copia e quebra em componentes */
    char *copy = xstrdup(buf);
    if (!copy) { snprintf(out, out_size, "%s", buf); return; }

    char *parts[64];
    int n = 0;
    char *tok = strtok(copy, "/");
    while (tok && n < 64) {
        parts[n++] = tok;
        tok = strtok(NULL, "/");
    }

    if (n == 0) {
        snprintf(out, out_size, "%s", buf);
        free(copy);
        return;
    }

    /* 4. Recompõe: prefixo ('/' ou '~'), depois abrevia todos menos o último */
    size_t pos = 0;

    /* Preserva ~ no início se o caminho começa com ~ */
    if (buf[0] == '~') {
        if (pos + 1 < out_size) out[pos++] = '~';
    } else if (buf[0] == '/') {
        if (pos + 1 < out_size) out[pos++] = '/';
    }

    for (int i = 0; i < n; ++i) {
        if (i == n - 1) {
            /* Último: completo */
            int w = snprintf(out + pos, out_size - pos, "%s", parts[i]);
            if (w > 0) pos += (size_t)w;
        } else {
            /* Abrevia: 1º caractere + '/' */
            if (pos + 2 < out_size) {
                out[pos++] = parts[i][0];
                out[pos++] = '/';
            }
        }
    }
    out[pos] = '\0';
    free(copy);
}

char *prompt_render(void)
{
    char cwd[4096];
    if (!getcwd(cwd, sizeof(cwd))) return xstrdup("? ");

    const char *home = getenv("HOME");
    if (!home) {
        struct passwd *pw = getpwuid(getuid());
        if (pw) home = pw->pw_dir;
    }

    char shortpath[4096];
    shorten_path(cwd, home, shortpath, sizeof(shortpath));

    size_t need = strlen(TH_ACCENT_BLUE) + strlen(shortpath) + strlen(TH_RESET) + 1 +
                  strlen(TH_ACCENT_GREEN) + sizeof(" \xe2\x9d\xaf ") + strlen(TH_RESET) + 1;
    char *out = malloc(need);
    if (!out) return NULL;
    snprintf(out, need, "%s%s%s %s\xe2\x9d\xaf%s ",
             TH_ACCENT_BLUE, shortpath, TH_RESET,
             TH_ACCENT_GREEN, TH_RESET);
    return out;
}
