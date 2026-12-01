/*
 * Defines the line buffer structure and size limit. Declares the function that
 * feeds it one byte.
 */
#ifndef HOTPOTATO_LINEBUF_H
#define HOTPOTATO_LINEBUF_H

#include <stdbool.h>
#include <stddef.h>

#define LINEBUF_SIZE 128

typedef struct {
    char data[LINEBUF_SIZE];
    size_t length;
    bool too_long;
    int telnet_skip;
} LineBuffer;

bool linebuf_push(LineBuffer *buffer, unsigned char byte); /* Feeds one byte. Returns true when it completes a line */

#endif
