#include "shell.h"
#include "builtins.h"
#include "external.h"
#include "history.h"
#include "linenoise.h"
#include "parser.h"
#include "progress.h"
#include "prompt.h"
#include "theme.h"
#include "util.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define PROGRESS_THRESHOLD_MS 500

/* ---------- Ctrl+C: precisa de 2 pressionamentos ---------- */
static volatile sig_atomic_t g_sigint_count = 0;

static void sigint_handler(int signum)
{
    (void)signum;
    g_sigint_count++;
    const char msg[] = "\n(Ctrl+C novamente para sair)\n";
    if (write(STDOUT_FILENO, msg, sizeof(msg) - 1) < 0) {}
}

static void install_sigint_handler(void)
{
    struct sigaction act;
    memset(&act, 0, sizeof(act));   /* zera para evitar SA_RESETHAND acidental */
    act.sa_handler = sigint_handler;
    act.sa_flags = 0;               /* handler persistente */
    sigemptyset(&act.sa_mask);
    sigaction(SIGINT, &act, NULL);
}

/* ---------- redirecionamento ---------- */
static int apply_redirects(const SimpleCmd *c)
{
    if (c->in_file) {
        int fd = open(c->in_file, O_RDONLY);
        if (fd < 0) {
            fprintf(stderr, "%s< %s: %s%s\n",
                    TH_ACCENT_RED, c->in_file, strerror(errno), TH_RESET);
            return -1;
        }
        if (dup2(fd, STDIN_FILENO) < 0) { close(fd); return -1; }
        close(fd);
    }
    if (c->out_file) {
        int flags = O_WRONLY | O_CREAT | (c->out_append ? O_APPEND : O_TRUNC);
        int fd = open(c->out_file, flags, 0644);
        if (fd < 0) {
            fprintf(stderr, "%s> %s: %s%s\n",
                    TH_ACCENT_RED, c->out_file, strerror(errno), TH_RESET);
            return -1;
        }
        if (dup2(fd, STDOUT_FILENO) < 0) { close(fd); return -1; }
        close(fd);
    }
    if (c->err_file) {
        int fd = open(c->err_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) {
            fprintf(stderr, "%s2> %s: %s%s\n",
                    TH_ACCENT_RED, c->err_file, strerror(errno), TH_RESET);
            return -1;
        }
        if (dup2(fd, STDERR_FILENO) < 0) { close(fd); return -1; }
        close(fd);
    }
    return 0;
}

/* ---------- pipeline sem progresso ---------- */
static void run_pipeline_plain(Pipeline *pl, History *history)
{
    if (pl->ncmds == 1) {
        SimpleCmd *c = &pl->cmds[0];
        if (!c->in_file && !c->out_file && !c->err_file) {
            if (strcmp(c->argv[0], "history") == 0) {
                history_print(history);
                return;
            }
            if (builtin_is_builtin(c->argv[0])) {
                int rc = builtin_dispatch(c->argc, c->argv);
                if (rc == -1) exit(0);
                return;
            }
        }
    }

    int n = pl->ncmds;
    int (*pipes)[2] = calloc((size_t)(n - 1), sizeof(int[2]));
    if (!pipes && n > 1) { return; }

    for (int i = 0; i < n - 1; ++i) {
        if (pipe(pipes[i]) < 0) {
            for (int j = 0; j < i; ++j) { close(pipes[j][0]); close(pipes[j][1]); }
            free(pipes);
            return;
        }
    }

    pid_t *pids = calloc((size_t)n, sizeof(pid_t));
    if (!pids) { free(pipes); return; }

    for (int i = 0; i < n; ++i) {
        SimpleCmd *c = &pl->cmds[i];
        pid_t pid = fork();
        if (pid < 0) break;
        if (pid == 0) {
            if (i > 0) dup2(pipes[i - 1][0], STDIN_FILENO);
            if (i < n - 1) dup2(pipes[i][1], STDOUT_FILENO);
            for (int j = 0; j < n - 1; ++j) { close(pipes[j][0]); close(pipes[j][1]); }
            if (apply_redirects(c) < 0) _exit(1);
            if (c->argc == 0) _exit(1);
            execvp(c->argv[0], c->argv);
            fprintf(stderr, "%s%s: %s%s\n",
                    TH_ACCENT_RED, c->argv[0], strerror(errno), TH_RESET);
            _exit(127);
        }
        pids[i] = pid;
        if (i > 0) close(pipes[i - 1][0]);
        if (i < n - 1) close(pipes[i][1]);
    }

    for (int i = 0; i < n; ++i)
        if (pids[i] > 0) { int st; while (waitpid(pids[i], &st, 0) < 0 && errno == EINTR) {} }

    free(pids);
    free(pipes);
}

/* ---------- execução de linha ---------- */
int shell_execute_line(char *line, History *history)
{
    Pipeline pl = {0};
    if (pipeline_parse(line, &pl) < 0) {
        fprintf(stderr, "%sshell: syntax error%s\n",
                TH_ACCENT_RED, TH_RESET);
        return 1;
    }
    if (pl.ncmds == 0) {
        pipeline_free(&pl);
        return 1;
    }

    if (pl.ncmds == 1 && pl.cmds[0].argc > 0 &&
        strcmp(pl.cmds[0].argv[0], "exit") == 0) {
        pipeline_free(&pl);
        return 0;
    }

    history_push(history, line);

    int is_builtin_only = 0;
    if (pl.ncmds == 1 && pl.cmds[0].argc > 0 &&
        !pl.cmds[0].in_file && !pl.cmds[0].out_file && !pl.cmds[0].err_file &&
        builtin_is_builtin(pl.cmds[0].argv[0])) {
        is_builtin_only = 1;
    }

    if (is_builtin_only) {
        run_pipeline_plain(&pl, history);
    } else {
        run_pipeline_with_progress(&pl, PROGRESS_THRESHOLD_MS);
    }

    pipeline_free(&pl);
    return 1;
}

/* ---------- completion (Tab) ---------- */
static void completion_cb(const char *buf, linenoiseCompletions *lc)
{
    if (!buf || !*buf) {
        DIR *dir = opendir(".");
        if (!dir) return;
        struct dirent *e;
        while ((e = readdir(dir)) != NULL) {
            if (e->d_name[0] == '.') continue;
            linenoiseAddCompletion(lc, e->d_name);
        }
        closedir(dir);
        return;
    }

    const char *last_space = strrchr(buf, ' ');
    const char *prefix = last_space ? last_space + 1 : buf;

    DIR *dir = opendir(".");
    if (!dir) return;
    struct dirent *e;
    size_t plen = strlen(prefix);
    while ((e = readdir(dir)) != NULL) {
        if (e->d_name[0] == '.' && prefix[0] != '.') continue;
        if (strncmp(e->d_name, prefix, plen) == 0) {
            linenoiseAddCompletion(lc, e->d_name);
        }
    }
    closedir(dir);
}

/* ---------- histórico persistente com permissão 600 ---------- */
static void save_history_secure(const char *path)
{
    /* Garante que o arquivo tenha permissão 600 (contém comandos sensíveis) */
    int fd = open(path, O_WRONLY | O_CREAT, 0600);
    if (fd >= 0) close(fd);
    linenoiseHistorySave(path);
}

/* ---------- loop principal ---------- */
int shell_run(void)
{
    History history;
    history_init(&history);

    install_sigint_handler();

    /* Multi-line: refresh estável ao editar no meio da linha */
    linenoiseSetMultiLine(1);
    linenoiseHistorySetMaxLen(1000);
    linenoiseSetCompletionCallback(completion_cb);
    /* SEM hints (autossugestão removida) */

    const char *hist_file = getenv("HISTFILE");
    int hist_file_is_tilde = 0;
    if (!hist_file) {
        hist_file = "~/.my_shell_history";
        hist_file_is_tilde = 1;
    } else if (hist_file[0] == '~') {
        hist_file_is_tilde = 1;
    }
    if (!hist_file_is_tilde) {
        linenoiseHistoryLoad(hist_file);
    }

    for (;;) {
        char *prompt = prompt_render();
        char *line = linenoise(prompt ? prompt : "$ ");
        free(prompt);

        if (!line) {
            /* EOF (Ctrl+D) ou Ctrl+C */
            if (g_sigint_count >= 2) {
                putchar('\n');
                break;
            }
            if (g_sigint_count == 1) {
                /* 1º Ctrl+C: continua o loop */
                continue;
            }
            /* Ctrl+D: sai limpo */
            putchar('\n');
            break;
        }

        /* Reset contador após linha bem-sucedida */
        g_sigint_count = 0;

        char *trimmed = line;
        while (*trimmed == ' ' || *trimmed == '\t') trimmed++;
        if (*trimmed) {
            linenoiseHistoryAdd(trimmed);
            if (!shell_execute_line(trimmed, &history)) {
                linenoiseFree(line);
                break;
            }
        }
        linenoiseFree(line);
    }

    if (!hist_file_is_tilde) {
        save_history_secure(hist_file);
    }

    history_free(&history);
    return 0;
}
