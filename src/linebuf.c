/*
 * Collects incoming bytes until a full line has arrived. Handles backspace and
 * telnet bytes, and discards overlong lines.
 */

#include "linebuf.h"

#define TELNET_IAC 255
#define TELNET_FIRST_OPTION_COMMAND 251 

bool linebuf_push(LineBuffer *buffer, unsigned char byte)
{
    /* telnet: IAC <command> [<option>] */
    if (buffer->telnet_skip == 2) {
        buffer->telnet_skip =
            (byte >= TELNET_FIRST_OPTION_COMMAND && byte != TELNET_IAC) ? 1 : 0;
        return false;
    }
    if (buffer->telnet_skip == 1) {
        buffer->telnet_skip = 0;
        return false;
    }
    if (byte == TELNET_IAC) {
        buffer->telnet_skip = 2;
        return false;
    }

    if (byte == '\n') {
        bool complete = !buffer->too_long;
        buffer->data[buffer->length] = '\0';
        buffer->length = 0;
        buffer->too_long = false;
        return complete;
    }
    if (byte == '\b' || byte == 127) {
        if (buffer->length > 0)
            buffer->length--;
        return false;
    }
    if (byte < 32 || byte > 126)
        return false;

    if (buffer->length + 1 >= LINEBUF_SIZE)
        buffer->too_long = true;
    else
        buffer->data[buffer->length++] = (char)byte;
    return false;
}
