/*
 * Draws a word as large letters made of '#'. Players have to read it and type
 * it: copying it from the terminal only copies '#' and spaces.
 */
#ifndef HOTPOTATO_BANNER_H
#define HOTPOTATO_BANNER_H

#include <stddef.h>

#define BANNER_ROWS 5
#define BANNER_MAX_LETTERS 12 /* 72 columns, fits an 80 column terminal */
/* BANNER_SIZE holds the longest word and the final '\0'.
 * Per row: 4 spaces of indent, 6 columns per letter and "\r\n". */
#define BANNER_SIZE (BANNER_ROWS * (4 + BANNER_MAX_LETTERS * 6 + 2) + 1)

/*
 * Draws lowercase letters, digits and '_'.
 * Writes BANNER_ROWS lines ending in "\r\n". Returns the length, or 0 if the
 * word cannot be drawn or `size` is too small.
 */
size_t banner_render(const char *word, char *out, size_t size);

#endif
