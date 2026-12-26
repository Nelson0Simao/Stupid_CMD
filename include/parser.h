#ifndef PARSER_H
#define PARSER_H

#include <stddef.h>

typedef struct {
    char  *argv[256];
    int    argc;
    char  *in_file;
    char  *out_file;
    int    out_append;
    char  *err_file;
} SimpleCmd;

typedef struct {
    SimpleCmd *cmds;
    int        ncmds;
} Pipeline;

int  parse_line(char *line, char *argv[], int max_args);
int  pipeline_parse(char *line, Pipeline *out);
void pipeline_free(Pipeline *p);

#endif /* PARSER_H */
