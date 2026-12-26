#include "history.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void history_init(History *h)
{
    memset(h, 0, sizeof(*h));
}

void history_push(History *h, const char *line)
{
    if (!line || !*line) return;

    /* Não duplica última entrada (comportamento fish/bash) */
    if (h->count > 0) {
        int last = (h->next - 1 + HISTORY_MAX) % HISTORY_MAX;
        if (last < h->count && strcmp(h->entries[last], line) == 0)
            return;
    }

    int idx = h->next;
    free(h->entries[idx]);
    h->entries[idx] = xstrdup(line);
    h->next = (h->next + 1) % HISTORY_MAX;
    if (h->count < HISTORY_MAX) h->count++;
}

void history_print(const History *h)
{
    int start = (h->next - h->count + HISTORY_MAX) % HISTORY_MAX;
    for (int i = 0; i < h->count; ++i) {
        int idx = (start + i) % HISTORY_MAX;
        printf("%4d  %s\n", i + 1, h->entries[idx]);
    }
}

void history_free(History *h)
{
    for (int i = 0; i < HISTORY_MAX; ++i) {
        free(h->entries[i]);
        h->entries[i] = NULL;
    }
    h->count = h->next = 0;
}
