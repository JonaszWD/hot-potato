/*
 * TCP is a byte stream, so one recv() can return half a line or several lines.
 * A LineBuffer collects bytes and hands out complete lines.
 *
 * It accepts "\n" and "\r\n", handles backspace, and drops control bytes and
 * telnet negotiation sequences. Lines that are too long are discarded.
 */
#ifndef HOTPOTATO_LINEBUF_H
#define HOTPOTATO_LINEBUF_H

#include <stdbool.h>
#include <stddef.h>

#define LINEBUF_SIZE 128 /* longest line, including the final '\0' */

typedef struct {
    char data[LINEBUF_SIZE];
    size_t length;
    bool too_long;
    int telnet_skip;
} LineBuffer; /* start with {0} */

/*
 * Feeds one byte. Returns true when it completes a line, which is then in
 * buffer->data until the next call.
 */
bool linebuf_push(LineBuffer *buffer, unsigned char byte);

#endif
