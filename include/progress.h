#ifndef PROGRESS_H
#define PROGRESS_H

#include "parser.h"   /* traz Pipeline e SimpleCmd */
#include <sys/types.h>

/* Roda um comando (argv) com barra de progresso se demorar mais que
 * `threshold_ms`. Retorna o exit code do filho. */
int run_with_progress(char *const argv[], int threshold_ms);

/* Versão para pipelines: recebe o Pipeline já parseado e executa
 * com progresso. Retorna 0 em sucesso, 1 em erro. */
int run_pipeline_with_progress(Pipeline *pl, int threshold_ms);

#endif /* PROGRESS_H */
