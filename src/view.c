/*
 * Builds the display's copy of the game state from server lines. Reports what
 * to animate and ignores broken lines.
 */

#include "view.h"

#include <stdio.h>
#include <string.h>

void view_reset(View *view)
{
    memset(view, 0, sizeof *view);
    view->holder = GAME_NOBODY;
    view->winner = GAME_NOBODY;
}

static bool known(const View *view, int id)
{
    return id >= 0 && id < GAME_MAX_PLAYERS && view->players[id].used;
}

ViewEvent view_apply(View *view, const char *line)
{
    ViewEvent event = {VIEW_IGNORED, GAME_NOBODY, GAME_NOBODY};
    char command[8] = "";
    char name[GAME_MAX_NAME + 1] = "";
    char status[8] = "";
    int a = GAME_NOBODY;
    int b = GAME_NOBODY;

    if (sscanf(line, "%7s", command) != 1)
        return event;

    if (strcmp(command, "RESET") == 0) {
        view_reset(view);
        event.type = VIEW_CHANGED;
    } else if (strcmp(command, "START") == 0) {
        for (int i = 0; i < GAME_MAX_PLAYERS; i++)
            if (view->players[i].used)
                view->players[i].status = STATUS_ALIVE;
        view->running = true;
        view->round = 0;
        view->holder = GAME_NOBODY;
        view->winner = GAME_NOBODY;
        event.type = VIEW_CHANGED;
    } else if (strcmp(command, "PLAYER") == 0) {
        if (sscanf(line, "%*s %d %15s %7s", &a, name, status) != 3 || a < 0 ||
            a >= GAME_MAX_PLAYERS)
            return event;
        Player *player = &view->players[a];
        player->used = true;
        snprintf(player->name, sizeof player->name, "%s", name);
        if (strcmp(status, "alive") == 0)
            player->status = STATUS_ALIVE;
        else if (strcmp(status, "out") == 0)
            player->status = STATUS_OUT;
        else
            player->status = STATUS_WAITING;
        event.type = VIEW_CHANGED;
    } else if (strcmp(command, "ROUND") == 0) {
        if (sscanf(line, "%*s %d", &a) != 1)
            return event;
        view->running = true;
        view->round = a;
        view->holder = GAME_NOBODY;
        event.type = VIEW_CHANGED;
    } else if (strcmp(command, "PASS") == 0) {
        if (sscanf(line, "%*s %d %d", &a, &b) != 2 || !known(view, a) ||
            !known(view, b))
            return event;
        view->holder = b;
        event = (ViewEvent){VIEW_PASSED, a, b};
    } else {
        /* All remaining commands name one known player. */
        if (sscanf(line, "%*s %d", &a) != 1 || !known(view, a))
            return event;
        event.from = a;
        if (strcmp(command, "LEAVE") == 0) {
            view->players[a].used = false;
            if (view->holder == a)
                view->holder = GAME_NOBODY;
            event.type = VIEW_CHANGED;
        } else if (strcmp(command, "BOMB") == 0) {
            view->holder = a;
            event.type = VIEW_CHANGED;
        } else if (strcmp(command, "WRONG") == 0) {
            event.type = VIEW_WRONG;
        } else if (strcmp(command, "BOOM") == 0) {
            view->players[a].status = STATUS_OUT;
            view->holder = GAME_NOBODY;
            event.type = VIEW_BOOM;
        } else if (strcmp(command, "WIN") == 0) {
            view->running = false;
            view->holder = GAME_NOBODY;
            view->winner = a;
            /* Keep the name: the winner may disconnect afterwards. */
            snprintf(view->winner_name, sizeof view->winner_name, "%s",
                     view->players[a].name);
            event.type = VIEW_WIN;
        }
    }
    return event;
}
