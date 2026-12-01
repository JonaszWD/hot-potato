/*
 * Hot Potato game rules.
 *
 * This module is pure logic: no sockets, no threads and no clock. Every call
 * changes the Game and appends the things that happened to an EventList. The
 * caller delivers the events and runs the timer the game asks for.
 *
 * The functions are not thread safe. The server calls them with its mutex held.
 */
#ifndef HOTPOTATO_GAME_H
#define HOTPOTATO_GAME_H

#include <stdbool.h>
#include <stdint.h>

#define GAME_MAX_PLAYERS 64
#define GAME_MAX_NAME 15
#define GAME_MAX_EVENTS 16
#define GAME_NOBODY (-1)

typedef enum {
    PHASE_LOBBY, /* waiting for the operator to start a game */
    PHASE_ROUND, /* somebody holds the bomb and the fuse is burning */
    PHASE_PAUSE  /* short break between an explosion and the next round */
} GamePhase;

typedef enum {
    STATUS_WAITING, /* joined, not part of the current game */
    STATUS_ALIVE,
    STATUS_OUT
} PlayerStatus;

typedef struct {
    bool used;
    char name[GAME_MAX_NAME + 1];
    PlayerStatus status;
} Player;

typedef enum {
    EV_JOINED,      /* player, status, count = players connected */
    EV_LEFT,        /* player, count = players connected */
    EV_GAME_START,  /* count = players taking part */
    EV_ROUND_START, /* round, count = players still alive */
    EV_BOMB,        /* player now holds the bomb, word to type */
    EV_PASSED,      /* player passed to other (EV_BOMB follows) */
    EV_WRONG,       /* player typed the wrong thing, word is the new one */
    EV_NOT_HOLDER,  /* player typed something without having the bomb */
    EV_BOOM,        /* the bomb exploded on player, count = players alive */
    EV_WINNER       /* player won the game */
} EventType;

typedef struct {
    EventType type;
    int player;
    int other;
    char name[GAME_MAX_NAME + 1];       /* name of player */
    char other_name[GAME_MAX_NAME + 1]; /* name of other */
    const char *word;
    PlayerStatus status;
    int round;
    int count;
} Event;

typedef struct {
    Event items[GAME_MAX_EVENTS];
    int count;
} EventList;

/* Returns a random 32-bit number. Tests pass in a predictable one. */
typedef uint32_t (*GameRandom)(void *context);

typedef struct {
    int fuse_min_ms;
    int fuse_max_ms;
    int pause_ms;
} GameConfig;

typedef struct {
    GameConfig config;
    GameRandom random;
    void *random_context;

    Player players[GAME_MAX_PLAYERS]; /* the index is the player id */
    GamePhase phase;
    int round;
    int holder;
    const char *word;

    /*
     * Timer request. Whenever timer_id changes, the caller has to (re)start a
     * timer of timer_ms milliseconds and call game_timer_expired() with that id
     * when it runs out. timer_ms == 0 means that no timer is needed.
     */
    unsigned timer_id;
    int timer_ms;
} Game;

typedef enum {
    GAME_ERR_BAD_NAME = -1,
    GAME_ERR_NAME_TAKEN = -2,
    GAME_ERR_FULL = -3,
    GAME_ERR_RUNNING = -4 /* nobody can join during a game */
} GameJoinError;

typedef enum {
    GAME_START_OK,
    GAME_START_ALREADY_RUNNING,
    GAME_START_NOT_ENOUGH_PLAYERS
} GameStartResult;

void game_init(Game *game, GameConfig config, GameRandom random, void *context);

/* 1-15 letters, digits, '_' or '-'. "DISPLAY" is reserved. */
bool game_valid_name(const char *name);

/* Returns the new player id, or a negative GameJoinError. */
int game_add_player(Game *game, const char *name, EventList *out);

void game_remove_player(Game *game, int id, EventList *out);

GameStartResult game_start(Game *game, EventList *out);

/* A line typed by a player. */
void game_input(Game *game, int id, const char *line, EventList *out);

/* Ignored if timer_id is not the current timer any more. */
void game_timer_expired(Game *game, unsigned timer_id, EventList *out);

int game_player_count(const Game *game);
int game_alive_count(const Game *game);

#endif
