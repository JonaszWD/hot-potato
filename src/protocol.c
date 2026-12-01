/*
 * Turns game events into readable sentences for players. Produces short
 * command lines and a full state snapshot for the display.
 */

#include "protocol.h"

#include <stdarg.h>
#include <stdio.h>

/* snprintf that returns the number of characters actually stored. */
static size_t format(char *out, size_t size, const char *fmt, ...)
{
    va_list args;

    if (size == 0)
        return 0;
    va_start(args, fmt);
    int written = vsnprintf(out, size, fmt, args);
    va_end(args);

    if (written < 0)
        return 0;
    return (size_t)written < size ? (size_t)written : size - 1;
}

static const char *status_name(PlayerStatus status)
{
    switch (status) {
    case STATUS_ALIVE:
        return "alive";
    case STATUS_OUT:
        return "out";
    case STATUS_WAITING:
        break;
    }
    return "waiting";
}

/* A message followed by the word in large letters. */
static size_t format_word(char *out, size_t size, const char *message,
                          const char *word)
{
    char banner[BANNER_SIZE];

    banner_render(word, banner, sizeof banner);
    return format(out, size, "%s:\r\n\r\n%s\r\n", message, banner);
}

size_t protocol_player_line(const Event *e, int viewer, char *out, size_t size)
{
    bool me = e->player == viewer;

    if (size > 0)
        out[0] = '\0';

    switch (e->type) {
    case EV_JOINED:
        if (me)
            return format(out, size,
                          "Welcome %s! Players here: %d. "
                          "Wait for the game to start.\r\n",
                          e->name, e->count);
        return format(out, size, "%s joined (%d players)\r\n", e->name,
                      e->count);
    case EV_LEFT:
        return format(out, size, "%s left (%d players)\r\n", e->name, e->count);
    case EV_GAME_START:
        return format(out, size, "\r\n=== NEW GAME with %d players ===\r\n",
                      e->count);
    case EV_ROUND_START:
        return format(out, size, "\r\n--- Round %d, %d players left ---\r\n",
                      e->round, e->count);
    case EV_BOMB:
        if (me) /* \a rings the terminal bell */
            return format_word(
                out, size, "\a\r\n*** YOU HAVE THE BOMB! *** Type this word",
                e->word);
        return format(out, size, "%s has the bomb\r\n", e->name);
    case EV_PASSED:
        if (me)
            return format(out, size, "passed to %s\r\n", e->other_name);
        return 0; /* the EV_BOMB that follows tells everyone else */
    case EV_WRONG:
        if (me)
            return format_word(out, size, "wrong! Type the new word", e->word);
        return 0;
    case EV_NOT_HOLDER:
        if (me)
            return format(out, size, "you don't have the bomb\r\n");
        return 0;
    case EV_BOOM:
        if (me)
            return format(out, size,
                          "\a\r\nBOOM!!! You are out. Stay and watch.\r\n");
        return format(out, size, "\r\nBOOM!!! %s is out\r\n", e->name);
    case EV_WINNER:
        if (me)
            return format(out, size, "\a\r\n*** YOU WIN! ***\r\n");
        return format(out, size, "\r\n*** %s wins the game! ***\r\n", e->name);
    }
    return 0;
}

size_t protocol_display_line(const Event *e, char *out, size_t size)
{
    if (size > 0)
        out[0] = '\0';

    switch (e->type) {
    case EV_JOINED:
        return format(out, size, "PLAYER %d %s %s\n", e->player, e->name,
                      status_name(e->status));
    case EV_LEFT:
        return format(out, size, "LEAVE %d\n", e->player);
    case EV_GAME_START:
        return format(out, size, "START\n");
    case EV_ROUND_START:
        return format(out, size, "ROUND %d\n", e->round);
    case EV_BOMB:
        return format(out, size, "BOMB %d\n", e->player);
    case EV_PASSED:
        return format(out, size, "PASS %d %d\n", e->player, e->other);
    case EV_WRONG:
        return format(out, size, "WRONG %d\n", e->player);
    case EV_BOOM:
        return format(out, size, "BOOM %d\n", e->player);
    case EV_WINNER:
        return format(out, size, "WIN %d\n", e->player);
    case EV_NOT_HOLDER:
        break;
    }
    return 0;
}

size_t protocol_display_snapshot(const Game *game, char *out, size_t size)
{
    size_t used = format(out, size, "RESET\n");

    for (int i = 0; i < GAME_MAX_PLAYERS; i++) {
        const Player *p = &game->players[i];
        if (p->used)
            used += format(out + used, size - used, "PLAYER %d %s %s\n", i,
                           p->name, status_name(p->status));
    }
    if (game->phase != PHASE_LOBBY)
        used += format(out + used, size - used, "ROUND %d\n", game->round);
    if (game->phase == PHASE_ROUND)
        used += format(out + used, size - used, "BOMB %d\n", game->holder);
    return used;
}
