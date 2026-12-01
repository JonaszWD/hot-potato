/*
 * Declares access to the word list. Notes that words must be drawable and fit
 * the letter limit.
 */
#ifndef HOTPOTATO_WORDS_H
#define HOTPOTATO_WORDS_H

#include <stddef.h>

size_t words_count(void);

/* index must be smaller than words_count(). */
const char *words_get(size_t index);

#endif
