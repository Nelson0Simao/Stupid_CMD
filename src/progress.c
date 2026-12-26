#include "progress.h"
#include "parser.h"
#include "theme.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Retorna tempo monotônico em milissegundos. */
static long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

/* Desenha a barra de progresso no stderr (não interfere com stdout). */
static void draw_progress(int tick, const char *label)
{
    static const char *frames[] = { "|", "/", "-", "\\" };
    const char *spin = frames[tick % 4];

    /* Barra animada: [-----] que cresce e volta */
    char bar[21];
    int pos = tick % 20;
    for (int i = 0; i < 20; ++i) {
        if (i == pos) bar[i] = '#';
        else bar[i] = '-';
    }
    bar[20] = '\0';

    fprintf(stderr, "\r%s[%s]%s %s %s (aguarde...)",
            TH_ACCENT_YELLOW, bar, TH_RESET, spin,
            label ? label : "executando");
    fflush(stderr);
}

static void clear_progress(void)
{
    fprintf(stderr, "\r\033[K");  /* \r + limpa linha */
    fflush(stderr);
}

/* Executa argv com barra de progresso. Retorna exit code do filho. */
int run_with_progress(char *const argv[], int threshold_ms)
{
    if (!argv || !argv[0]) return 1;

    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "%sfork: %s%s\n",
                TH_ACCENT_RED, strerror(errno), TH_RESET);
        return 1;
    }

    if (pid == 0) {
        /* Filho: executa direto (sem barra) */
        execvp(argv[0], argv);
        fprintf(stderr, "%s%s: %s%s\n",
                TH_ACCENT_RED, argv[0], strerror(errno), TH_RESET);
        _exit(127);
    }

    /* Pai: espera com polling, desenha progresso se demorar */
    long start = now_ms();
    int shown = 0;
    int tick = 0;
    int status = 0;

    for (;;) {
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) {
            /* Filho terminou */
            if (shown) clear_progress();
            break;
        }
        if (r < 0) {
            if (errno == EINTR) continue;
            if (shown) clear_progress();
            return 1;
        }

        long elapsed = now_ms() - start;
        if (elapsed >= threshold_ms) {
            draw_progress(tick++, argv[0]);
            shown = 1;
        }

        /* Dorme 100ms entre polls (evita 100% CPU) */
        struct timespec ts = { .tv_sec = 0, .tv_nsec = 100 * 1000 * 1000 };
        nanosleep(&ts, NULL);
    }

    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 1;
}

/* Executa pipeline com progresso no primeiro comando (heurística simples).
 * Para pipelines, o progresso é desenhado enquanto o primeiro filho roda. */
int run_pipeline_with_progress(Pipeline *pl, int threshold_ms)
{
    if (!pl || pl->ncmds == 0) return 1;

    /* Caso especial: 1 comando */
    if (pl->ncmds == 1) {
        return run_with_progress(pl->cmds[0].argv, threshold_ms);
    }

    /* Pipeline: cria pipes, forka todos, espera com progresso */
    int n = pl->ncmds;
    int (*pipes)[2] = calloc((size_t)(n - 1), sizeof(int[2]));
    if (!pipes) return 1;

    for (int i = 0; i < n - 1; ++i) {
        if (pipe(pipes[i]) < 0) {
            fprintf(stderr, "%spipe: %s%s\n",
                    TH_ACCENT_RED, strerror(errno), TH_RESET);
            for (int j = 0; j < i; ++j) { close(pipes[j][0]); close(pipes[j][1]); }
            free(pipes);
            return 1;
        }
    }

    pid_t *pids = calloc((size_t)n, sizeof(pid_t));
    if (!pids) { free(pipes); return 1; }

    for (int i = 0; i < n; ++i) {
        SimpleCmd *c = &pl->cmds[i];
        pid_t pid = fork();
        if (pid < 0) {
            fprintf(stderr, "%sfork: %s%s\n",
                    TH_ACCENT_RED, strerror(errno), TH_RESET);
            break;
        }
        if (pid == 0) {
            if (i > 0) dup2(pipes[i - 1][0], STDIN_FILENO);
            if (i < n - 1) dup2(pipes[i][1], STDOUT_FILENO);
            for (int j = 0; j < n - 1; ++j) { close(pipes[j][0]); close(pipes[j][1]); }
            execvp(c->argv[0], c->argv);
            fprintf(stderr, "%s%s: %s%s\n",
                    TH_ACCENT_RED, c->argv[0], strerror(errno), TH_RESET);
            _exit(127);
        }
        pids[i] = pid;
        if (i > 0) close(pipes[i - 1][0]);
        if (i < n - 1) close(pipes[i][1]);
    }

    /* Espera com progresso */
    long start = now_ms();
    int shown = 0, tick = 0;
    int remaining = n;

    while (remaining > 0) {
        int any_reaped = 0;
        for (int i = 0; i < n; ++i) {
            if (pids[i] <= 0) continue;
            int st;
            pid_t r = waitpid(pids[i], &st, WNOHANG);
            if (r == pids[i]) {
                pids[i] = 0;
                remaining--;
                any_reaped = 1;
            } else if (r < 0 && errno != EINTR) {
                pids[i] = 0;
                remaining--;
                any_reaped = 1;
            }
        }

        long elapsed = now_ms() - start;
        if (elapsed >= threshold_ms && remaining > 0) {
            draw_progress(tick++, "pipeline");
            shown = 1;
        }

        if (remaining > 0) {
            struct timespec ts = { .tv_sec = 0, .tv_nsec = 100 * 1000 * 1000 };
            nanosleep(&ts, NULL);
        }
        (void)any_reaped;
    }

    if (shown) clear_progress();

    free(pids);
    free(pipes);
    return 0;
}
