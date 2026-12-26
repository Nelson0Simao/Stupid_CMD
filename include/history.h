#ifndef HISTORY_H
#define HISTORY_H

#define HISTORY_MAX 1000

typedef struct {
    char *entries[HISTORY_MAX];
    int count;
    int next; /* índice circular */
} History;

void history_init(History *h);
void history_push(History *h, const char *line);
void history_print(const History *h);
void history_free(History *h);

#endif /* HISTORY_H */
