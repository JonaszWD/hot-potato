/*
 * Implements the game rules: joining, passing the bomb, explosions and the
 * winner. Uses no sockets, threads or clock, so it is easy to test.
 */

#include "game.h"

#include "words.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static bool is_player(const Game *game, int id)
{
    return id >= 0 && id < GAME_MAX_PLAYERS && game->players[id].used;
}

int game_player_count(const Game *game)
{
    int count = 0;
    for (int i = 0; i < GAME_MAX_PLAYERS; i++)
        if (game->players[i].used)
            count++;
    return count;
}

int game_alive_count(const Game *game)
{
    int count = 0;
    for (int i = 0; i < GAME_MAX_PLAYERS; i++)
        if (game->players[i].used && game->players[i].status == STATUS_ALIVE)
            count++;
    return count;
}

/* Appends an event about a player (or GAME_NOBODY) and returns it. */
static Event *emit(const Game *game, EventList *out, EventType type, int player)
{
    static Event overflow;
    Event *event = &overflow;

    if (out->count < GAME_MAX_EVENTS)
        event = &out->items[out->count++];

    memset(event, 0, sizeof *event);
    event->type = type;
    event->player = player;
    event->other = GAME_NOBODY;
    event->round = game->round;
    if (is_player(game, player)) {
        snprintf(event->name, sizeof event->name, "%s",
                 game->players[player].name);
        event->status = game->players[player].status;
    }
    return event;
}

static uint32_t random_below(Game *game, uint32_t limit)
{
    return game->random(game->random_context) % limit;
}

/* Picks a random living player other than `except`. */
static int random_alive(Game *game, int except)
{
    int candidates[GAME_MAX_PLAYERS];
    int count = 0;

    for (int i = 0; i < GAME_MAX_PLAYERS; i++)
        if (i != except && game->players[i].used &&
            game->players[i].status == STATUS_ALIVE)
            candidates[count++] = i;

    if (count == 0)
        return GAME_NOBODY;
    return candidates[random_below(game, (uint32_t)count)];
}

/* Picks a word that differs from the current one. */
static const char *next_word(Game *game)
{
    size_t count = words_count();
    size_t index = random_below(game, (uint32_t)count);

    if (game->word != NULL && strcmp(words_get(index), game->word) == 0)
        index = (index + 1) % count;
    return words_get(index);
}

static void set_timer(Game *game, int ms)
{
    game->timer_id++;
    game->timer_ms = ms;
}

static void give_bomb(Game *game, int id, EventList *out)
{
    game->holder = id;
    game->word = next_word(game);
    emit(game, out, EV_BOMB, id)->word = game->word;
}

static void start_round(Game *game, EventList *out)
{
    uint32_t span =
        (uint32_t)(game->config.fuse_max_ms - game->config.fuse_min_ms) + 1;

    game->phase = PHASE_ROUND;
    game->round++;
    emit(game, out, EV_ROUND_START, GAME_NOBODY)->count =
        game_alive_count(game);
    set_timer(game, game->config.fuse_min_ms + (int)random_below(game, span));
    give_bomb(game, random_alive(game, GAME_NOBODY), out);
}

/* Ends the game if only one player is left. */
static bool check_winner(Game *game, EventList *out)
{
    if (game_alive_count(game) > 1)
        return false;

    int winner = random_alive(game, GAME_NOBODY);
    game->phase = PHASE_LOBBY;
    game->holder = GAME_NOBODY;
    game->word = NULL;
    set_timer(game, 0);
    emit(game, out, EV_WINNER, winner);
    return true;
}

void game_init(Game *game, GameConfig config, GameRandom random, void *context)
{
    memset(game, 0, sizeof *game);
    if (config.fuse_min_ms < 1)
        config.fuse_min_ms = 1;
    if (config.fuse_max_ms < config.fuse_min_ms)
        config.fuse_max_ms = config.fuse_min_ms;
    if (config.pause_ms < 1)
        config.pause_ms = 1;
    game->config = config;
    game->random = random;
    game->random_context = context;
    game->phase = PHASE_LOBBY;
    game->holder = GAME_NOBODY;
}

bool game_valid_name(const char *name)
{
    size_t length = strlen(name);

    if (length < 1 || length > GAME_MAX_NAME)
        return false;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!isalnum(c) && c != '_' && c != '-')
            return false;
    }
    return strcasecmp(name, "DISPLAY") != 0;
}

int game_add_player(Game *game, const char *name, EventList *out)
{
    int free_id = GAME_NOBODY;

    if (!game_valid_name(name))
        return GAME_ERR_BAD_NAME;
    if (game->phase != PHASE_LOBBY)
        return GAME_ERR_RUNNING;

    for (int i = 0; i < GAME_MAX_PLAYERS; i++) {
        if (!game->players[i].used) {
            if (free_id == GAME_NOBODY)
                free_id = i;
        } else if (strcasecmp(game->players[i].name, name) == 0) {
            return GAME_ERR_NAME_TAKEN;
        }
    }
    if (free_id == GAME_NOBODY)
        return GAME_ERR_FULL;

    Player *player = &game->players[free_id];
    player->used = true;
    player->status = STATUS_WAITING;
    snprintf(player->name, sizeof player->name, "%s", name);

    emit(game, out, EV_JOINED, free_id)->count = game_player_count(game);
    return free_id;
}

void game_remove_player(Game *game, int id, EventList *out)
{
    if (!is_player(game, id))
        return;

    bool was_alive = game->players[id].status == STATUS_ALIVE;
    bool had_bomb = game->phase == PHASE_ROUND && game->holder == id;
    Event *left = emit(game, out, EV_LEFT, id);

    game->players[id].used = false;
    left->count = game_player_count(game);

    if (game->phase == PHASE_LOBBY || !was_alive)
        return;
    if (check_winner(game, out))
        return;
    if (had_bomb) /* the fuse keeps burning for the next holder */
        give_bomb(game, random_alive(game, GAME_NOBODY), out);
}

GameStartResult game_start(Game *game, EventList *out)
{
    if (game->phase != PHASE_LOBBY)
        return GAME_START_ALREADY_RUNNING;
    if (game_player_count(game) < 2)
        return GAME_START_NOT_ENOUGH_PLAYERS;

    for (int i = 0; i < GAME_MAX_PLAYERS; i++)
        if (game->players[i].used)
            game->players[i].status = STATUS_ALIVE;

    game->round = 0;
    emit(game, out, EV_GAME_START, GAME_NOBODY)->count =
        game_alive_count(game);
    start_round(game, out);
    return GAME_START_OK;
}

void game_input(Game *game, int id, const char *line, EventList *out)
{
    if (!is_player(game, id))
        return;

    /* Ignore blank lines and surrounding spaces. */
    while (isspace((unsigned char)*line))
        line++;
    size_t length = strlen(line);
    while (length > 0 && isspace((unsigned char)line[length - 1]))
        length--;
    if (length == 0)
        return;

    if (game->phase != PHASE_ROUND || game->holder != id) {
        emit(game, out, EV_NOT_HOLDER, id);
        return;
    }

    /* The big letters look like capitals, so either case is accepted. */
    if (strlen(game->word) != length ||
        strncasecmp(line, game->word, length) != 0) {
        game->word = next_word(game);
        emit(game, out, EV_WRONG, id)->word = game->word;
        return;
    }

    int target = random_alive(game, id);

    Event *passed = emit(game, out, EV_PASSED, id);
    passed->other = target;
    snprintf(passed->other_name, sizeof passed->other_name, "%s",
             game->players[target].name);
    give_bomb(game, target, out);
}

void game_timer_expired(Game *game, unsigned timer_id, EventList *out)
{
    if (timer_id != game->timer_id || game->timer_ms == 0)
        return;

    if (game->phase == PHASE_PAUSE) {
        start_round(game, out);
        return;
    }

    int victim = game->holder;
    game->players[victim].status = STATUS_OUT;
    game->holder = GAME_NOBODY;
    game->word = NULL;
    emit(game, out, EV_BOOM, victim)->count = game_alive_count(game);

    if (check_winner(game, out))
        return;
    game->phase = PHASE_PAUSE;
    set_timer(game, game->config.pause_ms);
}
