/*
 * What the display knows about the game, built from the lines the server sends.
 * No drawing and no sockets here, so it can be unit tested.
 */
#ifndef HOTPOTATO_VIEW_H
#define HOTPOTATO_VIEW_H

#include "game.h"

typedef enum {
    VIEW_IGNORED, /* unknown or broken line */
    VIEW_CHANGED,
    VIEW_PASSED, /* from -> to */
    VIEW_WRONG,  /* from */
    VIEW_BOOM,   /* from */
    VIEW_WIN     /* from */
} ViewEventType;

typedef struct {
    ViewEventType type;
    int from;
    int to;
} ViewEvent;

typedef struct {
    Player players[GAME_MAX_PLAYERS];
    bool running; /* a game is in progress */
    int round;
    int holder;
    int winner;
    char winner_name[GAME_MAX_NAME + 1];
} View;

void view_reset(View *view);

/* Applies one line (without the newline) and reports what to animate. */
ViewEvent view_apply(View *view, const char *line);

#endif
