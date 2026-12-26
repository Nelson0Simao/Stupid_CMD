#ifndef SUGGEST_H
#define SUGGEST_H

#include "history.h"

/* Inicializa subsistema de autossugestão com o histórico. */
void suggest_init(History *history);

/* Limpa subsistema (free de buffers internos). */
void suggest_cleanup(void);

/* Hook chamado pelo readline antes de cada redisplay.
 * Atualiza o ghost text com base no buffer atual. */
void suggest_refresh(void);

/* Tecla → : aceita a sugestão completa. */
int suggest_accept(int count, int key);

/* Tecla Alt+→ : aceita a primeira palavra da sugestão. */
int suggest_accept_word(int count, int key);

#endif /* SUGGEST_H */
