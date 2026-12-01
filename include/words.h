/*
 * The C words players have to type. Only characters that banner.h can draw,
 * and at most BANNER_MAX_LETTERS of them.
 */
#ifndef HOTPOTATO_WORDS_H
#define HOTPOTATO_WORDS_H

#include <stddef.h>

size_t words_count(void);

/* index must be smaller than words_count(). */
const char *words_get(size_t index);

#endif
