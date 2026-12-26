#include "shell.h"
#include "history.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char *argv[])
{
    if (argc >= 3 && strcmp(argv[1], "-c") == 0) {
        History history;
        history_init(&history);
        char buf[4096];
        strncpy(buf, argv[2], sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';
        shell_execute_line(buf, &history);
        history_free(&history);
        return 0;
    }
    return shell_run();
}
