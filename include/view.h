/*
 * Defines the display's game state and animation event types. Declares
 * functions to reset and update it.
 */
#ifndef HOTPOTATO_VIEW_H
#define HOTPOTATO_VIEW_H

#include "game.h"

typedef enum {
    VIEW_IGNORED, 
    VIEW_CHANGED,
    VIEW_PASSED,
    VIEW_WRONG,  
    VIEW_BOOM,   
    VIEW_WIN    
} ViewEventType;

typedef struct {
    ViewEventType type;
    int from;
    int to;
} ViewEvent;

typedef struct {
    Player players[GAME_MAX_PLAYERS];
    bool running; 
    int round;
    int holder;
    int winner;
    char winner_name[GAME_MAX_NAME + 1];
} View;

void view_reset(View *view);

/* Applies one line (without the newline) and reports what to animate. */
ViewEvent view_apply(View *view, const char *line);

#endif
