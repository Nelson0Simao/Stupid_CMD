#ifndef BUILTINS_H
#define BUILTINS_H

int  builtin_dispatch(int argc, char *argv[]);
int  builtin_is_builtin(const char *name);
void builtin_set_history_file(const char *path);

#endif /* BUILTINS_H */
