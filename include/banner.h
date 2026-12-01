/*
 * Defines the large-letter size limits. Declares the word drawing function.
 */
#ifndef HOTPOTATO_BANNER_H
#define HOTPOTATO_BANNER_H

#include <stddef.h>

#define BANNER_ROWS 5
#define BANNER_MAX_LETTERS 12 /* 72 columns, fits an 80 column terminal */
/* BANNER_SIZE holds the longest word and the final '\0'. */
#define BANNER_SIZE (BANNER_ROWS * (4 + BANNER_MAX_LETTERS * 6 + 2) + 1)

size_t banner_render(const char *word, char *out, size_t size);

#endif
