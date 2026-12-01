/*
 * Turns game events into the text lines sent over the network.
 *
 * Players (nc) get readable sentences. The display gets short machine readable
 * lines, described in README.md.
 */
#ifndef HOTPOTATO_PROTOCOL_H
#define HOTPOTATO_PROTOCOL_H

#include "banner.h"
#include "game.h"

#include <stddef.h>

#define HOTPOTATO_DEFAULT_PORT 5555

/* The longest message holds a word drawn in large letters. */
#define PROTOCOL_LINE_SIZE (BANNER_SIZE + 128)
/* Large enough for a snapshot of a full game. */
#define PROTOCOL_SNAPSHOT_SIZE (GAME_MAX_PLAYERS * 40 + 128)

/* First line a client sends to become a display instead of a player. */
#define PROTOCOL_DISPLAY_HELLO "DISPLAY"

/*
 * Writes the message that player `viewer` should see for this event.
 * Returns its length, or 0 if this player is not told about the event.
 */
size_t protocol_player_line(const Event *event, int viewer, char *out,
                            size_t size);

/* Same for the display. */
size_t protocol_display_line(const Event *event, char *out, size_t size);

/* The whole current state, sent to a display when it connects. */
size_t protocol_display_snapshot(const Game *game, char *out, size_t size);

#endif
