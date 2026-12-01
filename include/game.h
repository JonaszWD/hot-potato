/*
 * Declares the game data types: players, events, phases and settings. Declares
 * the functions the server and tests use to drive the game.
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
    PHASE_LOBBY, /* waiting for game start */
    PHASE_ROUND, /* holding the bomb */
    PHASE_PAUSE  /* break */
} GamePhase;

typedef enum {
    STATUS_WAITING, /* Players status: STATUS_WAITING -> wating for a next round (e.g. joined during the game */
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
    EV_BOMB,        /* player holds the bomb */
    EV_PASSED,      /* player passed to other */
    EV_WRONG,       /* player typed the wrong thing */
    EV_NOT_HOLDER,  /* player typed something without having the bomb */
    EV_BOOM,        /* bomb exploded on player */
    EV_WINNER       /* player won the game */
} EventType;

typedef struct {
    EventType type;
    int player;
    int other;
    char name[GAME_MAX_NAME + 1];
    char other_name[GAME_MAX_NAME + 1]; 
    const char *word;
    PlayerStatus status;
    int round;
    int count;
} Event;

typedef struct {
    Event items[GAME_MAX_EVENTS];
    int count;
} EventList;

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

    Player players[GAME_MAX_PLAYERS]; 
    GamePhase phase;
    int round;
    int holder;
    const char *word;
    unsigned timer_id; 
    int timer_ms;
} Game;

typedef enum {
    GAME_ERR_BAD_NAME = -1,
    GAME_ERR_NAME_TAKEN = -2,
    GAME_ERR_FULL = -3,
    GAME_ERR_RUNNING = -4 
} GameJoinError;

typedef enum {
    GAME_START_OK,
    GAME_START_ALREADY_RUNNING,
    GAME_START_NOT_ENOUGH_PLAYERS
} GameStartResult;

void game_init(Game *game, GameConfig config, GameRandom random, void *context);

bool game_valid_name(const char *name);

int game_add_player(Game *game, const char *name, EventList *out);

void game_remove_player(Game *game, int id, EventList *out);

GameStartResult game_start(Game *game, EventList *out);

void game_input(Game *game, int id, const char *line, EventList *out);

void game_timer_expired(Game *game, unsigned timer_id, EventList *out);

int game_player_count(const Game *game);
int game_alive_count(const Game *game);

#endif
