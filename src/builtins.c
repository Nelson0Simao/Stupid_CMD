#include "builtins.h"
#include "theme.h"
#include "util.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static const char *g_hist_file = NULL;

void builtin_set_history_file(const char *path) { g_hist_file = path; }

static int cmp_str(const void *a, const void *b)
{
    const char *const *sa = a;
    const char *const *sb = b;
    return strcmp(*sa, *sb);
}

/* Executa comando externo via fork+execvp (sem system(), não quebra raw mode) */
static int run_external(char *const argv[])
{
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        execvp(argv[0], argv);
        _exit(127);
    }
    int st;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}

/* ---------- ls ---------- */
static void do_ls(int argc, char *argv[])
{
    int show_all = 0, long_fmt = 0;
    const char *target = ".";
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] == '-' && argv[i][1] != '\0') {
            for (int j = 1; argv[i][j]; ++j) {
                if (argv[i][j] == 'a') show_all = 1;
                else if (argv[i][j] == 'l') long_fmt = 1;
            }
        } else {
            target = argv[i];
        }
    }

    DIR *dir = opendir(target);
    if (!dir) {
        fprintf(stderr, "%sls: %s: %s%s\n",
                TH_ACCENT_RED, target, strerror(errno), TH_RESET);
        return;
    }

    int color = isatty(STDOUT_FILENO);
    size_t cap = 64, n = 0;
    char **names = malloc(cap * sizeof(*names));
    if (!names) { closedir(dir); return; }

    struct dirent *e;
    while ((e = readdir(dir)) != NULL) {
        if (!show_all && e->d_name[0] == '.') continue;
        if (n == cap) {
            cap *= 2;
            char **tmp = realloc(names, cap * sizeof(*names));
            if (!tmp) break;
            names = tmp;
        }
        names[n++] = xstrdup(e->d_name);
    }
    closedir(dir);

    qsort(names, n, sizeof(*names), cmp_str);

    for (size_t i = 0; i < n; ++i) {
        char full[4096];
        snprintf(full, sizeof(full), "%s/%s", target, names[i]);
        struct stat st;
        int ok = (stat(full, &st) == 0);

        if (long_fmt && ok) {
            char m[11];
            m[0] = S_ISDIR(st.st_mode) ? 'd' : S_ISLNK(st.st_mode) ? 'l' : '-';
            m[1] = (st.st_mode & S_IRUSR) ? 'r' : '-';
            m[2] = (st.st_mode & S_IWUSR) ? 'w' : '-';
            m[3] = (st.st_mode & S_IXUSR) ? 'x' : '-';
            m[4] = (st.st_mode & S_IRGRP) ? 'r' : '-';
            m[5] = (st.st_mode & S_IWGRP) ? 'w' : '-';
            m[6] = (st.st_mode & S_IXGRP) ? 'x' : '-';
            m[7] = (st.st_mode & S_IROTH) ? 'r' : '-';
            m[8] = (st.st_mode & S_IWOTH) ? 'w' : '-';
            m[9] = (st.st_mode & S_IXOTH) ? 'x' : '-';
            m[10] = '\0';
            int isdir = S_ISDIR(st.st_mode);
            int isexec = (st.st_mode & 0111);
            const char *c = color && isdir ? TH_DIR :
                            color && isexec ? TH_EXEC : "";
            printf("%s %3lu %4u %4u %8ld %s%s%s\n",
                   m, (unsigned long)st.st_nlink,
                   (unsigned)st.st_uid, (unsigned)st.st_gid,
                   (long)st.st_size, c, names[i], color ? TH_RESET : "");
        } else if (ok) {
            int isdir = S_ISDIR(st.st_mode);
            int isexec = (st.st_mode & 0111);
            if (color && isdir) printf("%s%s%s\n", TH_DIR, names[i], TH_RESET);
            else if (color && isexec) printf("%s%s%s\n", TH_EXEC, names[i], TH_RESET);
            else printf("%s\n", names[i]);
        } else {
            printf("%s\n", names[i]);
        }
        free(names[i]);
    }
    free(names);
}

static void do_cd(int argc, char *argv[])
{
    const char *target = (argc > 1) ? argv[1] : getenv("HOME");
    if (!target) { fprintf(stderr, "%scd: HOME not set%s\n", TH_ACCENT_RED, TH_RESET); return; }
    if (chdir(target) != 0)
        fprintf(stderr, "%scd: %s: %s%s\n", TH_ACCENT_RED, target, strerror(errno), TH_RESET);
}

static void do_pwd(void)
{
    char buf[4096];
    if (getcwd(buf, sizeof(buf))) puts(buf);
    else fprintf(stderr, "%spwd: %s%s\n", TH_ACCENT_RED, strerror(errno), TH_RESET);
}

static void do_clear(void)
{
    fputs("\x1B[2J\x1B[1;1H", stdout);
    fflush(stdout);
}

static void do_mkdir(int argc, char *argv[])
{
    if (argc < 2) { fprintf(stderr, "%smkdir: missing operand%s\n", TH_ACCENT_RED, TH_RESET); return; }
    for (int i = 1; i < argc; ++i)
        if (mkdir(argv[i], 0755) != 0)
            fprintf(stderr, "%smkdir: %s: %s%s\n", TH_ACCENT_RED, argv[i], strerror(errno), TH_RESET);
}

static void do_touch(int argc, char *argv[])
{
    if (argc < 2) { fprintf(stderr, "%stouch: missing operand%s\n", TH_ACCENT_RED, TH_RESET); return; }
    for (int i = 1; i < argc; ++i) {
        int fd = open(argv[i], O_WRONLY | O_CREAT, 0644);
        if (fd < 0) fprintf(stderr, "%stouch: %s: %s%s\n", TH_ACCENT_RED, argv[i], strerror(errno), TH_RESET);
        else close(fd);
    }
}

static void do_export(int argc, char *argv[])
{
    if (argc < 2) {
        extern char **environ;
        for (char **e = environ; *e; ++e) puts(*e);
        return;
    }
    for (int i = 1; i < argc; ++i) {
        char *eq = strchr(argv[i], '=');
        if (!eq) { fprintf(stderr, "%sexport: %s: not VAR=value%s\n", TH_ACCENT_RED, argv[i], TH_RESET); continue; }
        *eq = '\0';
        if (setenv(argv[i], eq + 1, 1) != 0)
            fprintf(stderr, "%sexport: %s: %s%s\n", TH_ACCENT_RED, argv[i], strerror(errno), TH_RESET);
    }
}

static void do_unset(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) unsetenv(argv[i]);
}

/* ---------- recon (sem system!) ---------- */
static void recon_section(const char *label, char *const argv[])
{
    printf("%s[%s]%s ", TH_ACCENT_BLUE, label, TH_RESET);
    fflush(stdout);
    run_external(argv);
}

static void do_recon(int argc, char *argv[])
{
    (void)argc; (void)argv;
    printf("%s=== RECON ===%s\n", TH_ACCENT_PURPLE, TH_RESET);

    { char *a[] = {"id", NULL};                 recon_section("user",   a); }
    { char *a[] = {"uname", "-a", NULL};        recon_section("kernel", a); }
    { char *a[] = {"sh", "-c",
        "grep -E '^(PRETTY_NAME|VERSION)=' /etc/os-release 2>/dev/null", NULL};
      recon_section("os", a); }
    { char *a[] = {"ip", "-brief", "addr", NULL}; recon_section("net",   a); }
    { char *a[] = {"ss", "-tulpn", NULL};       recon_section("ports",  a); }
    { char *a[] = {"find", "/", "-perm", "-4000", "-type", "f", NULL};
      recon_section("suid", a); }
    { char *a[] = {"sh", "-c", "ls -la ~/.*history 2>/dev/null", NULL};
      recon_section("hist", a); }

    printf("%s=== END ===%s\n", TH_ACCENT_PURPLE, TH_RESET);
}

static void do_hist(int argc, char *argv[])
{
    if (argc < 2) {
        printf("%sUsage: hist [show|clear|disable|enable|file <path>]%s\n",
               TH_ACCENT_YELLOW, TH_RESET);
        return;
    }
    if (strcmp(argv[1], "show") == 0) {
        const char *f = g_hist_file ? g_hist_file : getenv("HISTFILE");
        if (!f) f = "~/.my_shell_history";
        char cmd[512];
        snprintf(cmd, sizeof(cmd), "tail -50 %s 2>/dev/null", f);
        char *a2[] = {"sh", "-c", cmd, NULL};
        run_external(a2);
    } else if (strcmp(argv[1], "clear") == 0) {
        const char *f = g_hist_file ? g_hist_file : getenv("HISTFILE");
        if (f) {
            int fd = open(f, O_WRONLY | O_TRUNC);
            if (fd >= 0) close(fd);
            printf("%shist: cleared %s%s\n", TH_ACCENT_GREEN, f, TH_RESET);
        }
    } else if (strcmp(argv[1], "disable") == 0) {
        setenv("HISTFILE", "", 1);
        printf("%shist: disabled%s\n", TH_ACCENT_GREEN, TH_RESET);
    } else if (strcmp(argv[1], "enable") == 0) {
        unsetenv("HISTFILE");
        printf("%shist: enabled%s\n", TH_ACCENT_GREEN, TH_RESET);
    } else if (strcmp(argv[1], "file") == 0 && argc >= 3) {
        builtin_set_history_file(argv[2]);
        printf("%shist: file set to %s%s\n", TH_ACCENT_GREEN, argv[2], TH_RESET);
    } else {
        fprintf(stderr, "%shist: unknown subcommand%s\n", TH_ACCENT_RED, TH_RESET);
    }
}

static void do_shred(int argc, char *argv[])
{
    if (argc < 2) { fprintf(stderr, "%sshred: missing file%s\n", TH_ACCENT_RED, TH_RESET); return; }
    for (int i = 1; i < argc; ++i) {
        int fd = open(argv[i], O_WRONLY);
        if (fd < 0) { fprintf(stderr, "%sshred: %s: %s%s\n", TH_ACCENT_RED, argv[i], strerror(errno), TH_RESET); continue; }
        struct stat st;
        if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode)) {
            char buf[4096];
            memset(buf, 0x00, sizeof(buf));
            off_t remaining = st.st_size;
            while (remaining > 0) {
                size_t chunk = (remaining > (off_t)sizeof(buf)) ? sizeof(buf) : (size_t)remaining;
                if (write(fd, buf, chunk) < 0) break;
                remaining -= (off_t)chunk;
            }
            fsync(fd);
        }
        close(fd);
        unlink(argv[i]);
    }
}

static void do_envdump(int argc, char *argv[])
{
    (void)argc; (void)argv;
    extern char **environ;
    for (char **e = environ; *e; ++e) puts(*e);
}

int builtin_is_builtin(const char *name)
{
    static const char *names[] = {
        "ls", "cd", "pwd", "clear", "mkdir", "touch",
        "exit", "history", "export", "unset",
        "recon", "hist", "shred", "envdump", NULL
    };
    for (int i = 0; names[i]; ++i)
        if (strcmp(name, names[i]) == 0) return 1;
    return 0;
}

int builtin_dispatch(int argc, char *argv[])
{
    if (argc == 0) return 0;
    const char *cmd = argv[0];

    if (strcmp(cmd, "ls") == 0)      { do_ls(argc, argv);      return 1; }
    if (strcmp(cmd, "cd") == 0)      { do_cd(argc, argv);      return 1; }
    if (strcmp(cmd, "pwd") == 0)     { do_pwd();               return 1; }
    if (strcmp(cmd, "clear") == 0)   { do_clear();             return 1; }
    if (strcmp(cmd, "mkdir") == 0)   { do_mkdir(argc, argv);   return 1; }
    if (strcmp(cmd, "touch") == 0)   { do_touch(argc, argv);   return 1; }
    if (strcmp(cmd, "export") == 0)  { do_export(argc, argv);  return 1; }
    if (strcmp(cmd, "unset") == 0)   { do_unset(argc, argv);   return 1; }
    if (strcmp(cmd, "recon") == 0)   { do_recon(argc, argv);   return 1; }
    if (strcmp(cmd, "hist") == 0)    { do_hist(argc, argv);    return 1; }
    if (strcmp(cmd, "shred") == 0)   { do_shred(argc, argv);   return 1; }
    if (strcmp(cmd, "envdump") == 0) { do_envdump(argc, argv); return 1; }
    if (strcmp(cmd, "exit") == 0)    { return -1; }

    return 0;
}
