#ifndef EXTERNAL_H
#define EXTERNAL_H

/* Executa comando externo com fork+execvp (sem shell intermediário).
 * Retorna 0 em sucesso, -1 em erro de execução. */
int external_run(int argc, char *argv[]);

#endif /* EXTERNAL_H */
