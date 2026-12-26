#ifndef SHELL_H
#define SHELL_H
#include "history.h"
int shell_run(void);
int shell_execute_line(char *line, History *history);
#endif
