/*
 * Unit tests for the game rules. Uses predictable random numbers for
 * repeatable results.
 */

#include "banner.h"
#include "game.h"
#include "words.h"

#include "test.h"

#include <ctype.h>

static const GameConfig CONFIG = {1000, 5000, 500};

static Game game;
static EventList events;
static uint32_t random_value;

/* A "random" generator that returns whatever the test chose. */
static uint32_t fixed_random(void *context)
{
    return *(uint32_t *)context;
}

static void setup(int players)
{
    static const char *const names[] = {"ana", "ben", "cat"};

    random_value = 0;
    game_init(&game, CONFIG, fixed_random, &random_value);
    for (int i = 0; i < players; i++)
        game_add_player(&game, names[i], &events);
    events.count = 0;
}

static void start(int players)
{
    setup(players);
    CHECK(game_start(&game, &events) == GAME_START_OK);
}

/* The helpers below keep only the events of the latest action. */
static int join(const char *name)
{
    events.count = 0;
    return game_add_player(&game, name, &events);
}

static void leave(int id)
{
    events.count = 0;
    game_remove_player(&game, id, &events);
}

static void expire(void)
{
    events.count = 0;
    game_timer_expired(&game, game.timer_id, &events);
}

static void type_line(int id, const char *line)
{
    events.count = 0;
    game_input(&game, id, line, &events);
}

static const Event *find(EventType type)
{
    for (int i = 0; i < events.count; i++)
        if (events.items[i].type == type)
            return &events.items[i];
    return NULL;
}

static void test_names(void)
{
    CHECK(game_valid_name("A_b-9"));
    CHECK(game_valid_name("abcdefghijklmno"));
    CHECK(!game_valid_name(""));
    CHECK(!game_valid_name("abcdefghijklmnop"));
    CHECK(!game_valid_name("two words"));
    CHECK(!game_valid_name("semi;colon"));
    CHECK(!game_valid_name("display"));
}

static void test_join(void)
{
    char name[GAME_MAX_NAME + 1];
    setup(0);

    CHECK(join("marta") == 0);
    CHECK(events.count == 1);
    CHECK(find(EV_JOINED) != NULL);
    CHECK_STR(events.items[0].name, "marta");
    CHECK(events.items[0].count == 1);
    CHECK(join("MARTA") == GAME_ERR_NAME_TAKEN);
    CHECK(join("no way") == GAME_ERR_BAD_NAME);

    for (int i = 1; i < GAME_MAX_PLAYERS; i++) {
        snprintf(name, sizeof name, "p%d", i);
        CHECK(join(name) == i);
    }
    CHECK(join("late") == GAME_ERR_FULL);
}

static void test_start(void)
{
    setup(1);
    CHECK(game_start(&game, &events) == GAME_START_NOT_ENOUGH_PLAYERS);
    CHECK(events.count == 0);

    start(3);
    CHECK(game.phase == PHASE_ROUND);
    CHECK(game.round == 1);
    CHECK(game_alive_count(&game) == 3);
    CHECK(find(EV_GAME_START) != NULL);
    CHECK(find(EV_ROUND_START) != NULL);
    CHECK(find(EV_BOMB)->player == game.holder);
    CHECK(find(EV_BOMB)->word == game.word);
    CHECK(game_start(&game, &events) == GAME_START_ALREADY_RUNNING);
}

static void test_fuse_stays_in_range(void)
{
    const uint32_t values[] = {0, 1, 4000, 4001, 123456789, UINT32_MAX};

    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        setup(2);
        random_value = values[i];
        game_start(&game, &events);
        CHECK(game.timer_ms >= CONFIG.fuse_min_ms);
        CHECK(game.timer_ms <= CONFIG.fuse_max_ms);
    }
}

static void test_correct_word_passes_bomb(void)
{
    char answer[64];
    start(3);

    int holder = game.holder;
    const char *word = game.word;
    unsigned timer = game.timer_id;
    type_line(holder, word);

    CHECK(game.holder != holder);
    CHECK(game.word != word);
    CHECK(game.timer_id == timer); /* passing does not reset the fuse */
    CHECK(find(EV_PASSED)->player == holder);
    CHECK(find(EV_PASSED)->other == game.holder);
    CHECK(find(EV_BOMB)->player == game.holder);

    /* Capital letters and surrounding spaces are fine too. */
    holder = game.holder;
    snprintf(answer, sizeof answer, "  %s \t", game.word);
    for (char *c = answer; *c != '\0'; c++)
        *c = (char)toupper((unsigned char)*c);
    type_line(holder, answer);
    CHECK(game.holder != holder);
}

static void test_wrong_word_gives_new_word(void)
{
    char longer[64];
    char shorter[64];
    start(2);

    int holder = game.holder;
    unsigned timer = game.timer_id;

    /* Nonsense, one letter too many and one letter too few. */
    for (int attempt = 0; attempt < 3; attempt++) {
        const char *old = game.word;
        snprintf(longer, sizeof longer, "%sx", old);
        snprintf(shorter, sizeof shorter, "%.*s", (int)strlen(old) - 1, old);
        const char *const answers[] = {"nonsense", longer, shorter};

        type_line(holder, answers[attempt]);
        CHECK(game.word != old);
        CHECK(find(EV_WRONG)->word == game.word);
    }

    CHECK(game.holder == holder);
    CHECK(game.timer_id == timer); /* the fuse keeps burning */
}

static void test_ignored_input(void)
{
    start(2);
    int holder = game.holder;

    type_line(holder, "   ");
    CHECK(events.count == 0);

    type_line(1 - holder, game.word); /* only the holder can pass */
    CHECK(events.count == 1);
    CHECK(find(EV_NOT_HOLDER) != NULL);
    CHECK(game.holder == holder);

    type_line(-1, "x");
    CHECK(events.count == 0);
    type_line(GAME_MAX_PLAYERS, "x");
    CHECK(events.count == 0);
    leave(40);
    CHECK(events.count == 0);
}

static void test_explosion_then_next_round(void)
{
    start(3);
    int victim = game.holder;
    unsigned old_timer = game.timer_id;
    expire();

    CHECK(find(EV_BOOM)->player == victim);
    CHECK(find(EV_BOOM)->count == 2);
    CHECK(game.players[victim].status == STATUS_OUT);
    CHECK(game.phase == PHASE_PAUSE);
    CHECK(game.holder == GAME_NOBODY);
    CHECK(game.timer_ms == CONFIG.pause_ms);

    events.count = 0;
    game_timer_expired(&game, old_timer, &events); /* too late: ignored */
    CHECK(events.count == 0);
    CHECK(game.phase == PHASE_PAUSE);

    expire();
    CHECK(game.phase == PHASE_ROUND);
    CHECK(game.round == 2);

    /* The eliminated player never gets the bomb again. */
    for (uint32_t i = 0; i < 100; i++) {
        random_value = i;
        int holder = game.holder;
        type_line(holder, game.word);
        CHECK(game.holder != victim);
        CHECK(game.holder != holder);
    }
}

static void test_winner(void)
{
    start(2);
    int loser = game.holder;
    expire();

    CHECK(find(EV_WINNER)->player == 1 - loser);
    CHECK(game.phase == PHASE_LOBBY);
    CHECK(game.timer_ms == 0);

    /* A new game brings everybody back. */
    CHECK(game_start(&game, &events) == GAME_START_OK);
    CHECK(game_alive_count(&game) == 2);
    CHECK(game.round == 1);
}

static void test_nobody_joins_during_game(void)
{
    start(3);
    CHECK(join("late") == GAME_ERR_RUNNING);
    CHECK(events.count == 0);

    expire();
    CHECK(game.phase == PHASE_PAUSE);
    CHECK(join("late") == GAME_ERR_RUNNING);

    expire();
    expire(); /* the game is over */
    CHECK(join("late") >= 0);
}

static void test_holder_leaves(void)
{
    start(3);
    int holder = game.holder;
    unsigned timer = game.timer_id;
    leave(holder);

    CHECK(find(EV_LEFT) != NULL);
    CHECK(find(EV_BOMB) != NULL);
    CHECK(game.holder != holder);
    CHECK(game.timer_id == timer);
    CHECK(game.phase == PHASE_ROUND);
}

static void test_leaving_can_decide_the_game(void)
{
    start(2);
    int holder = game.holder;
    leave(1 - holder);

    CHECK(find(EV_WINNER)->player == holder);
    CHECK(game.phase == PHASE_LOBBY);
    CHECK(game.timer_ms == 0);

    /* The same during the pause between rounds. */
    start(3);
    expire();
    int leaver = 0;
    while (game.players[leaver].status != STATUS_ALIVE)
        leaver++;
    leave(leaver);

    CHECK(find(EV_WINNER) != NULL);
    CHECK(game.phase == PHASE_LOBBY);
}

static void test_words_can_be_drawn(void)
{
    char banner[BANNER_SIZE];

    for (size_t i = 0; i < words_count(); i++)
        CHECK(banner_render(words_get(i), banner, sizeof banner) > 0);
}

int main(void)
{
    RUN(test_names);
    RUN(test_join);
    RUN(test_start);
    RUN(test_fuse_stays_in_range);
    RUN(test_correct_word_passes_bomb);
    RUN(test_wrong_word_gives_new_word);
    RUN(test_ignored_input);
    RUN(test_explosion_then_next_round);
    RUN(test_winner);
    RUN(test_nobody_joins_during_game);
    RUN(test_holder_leaves);
    RUN(test_leaving_can_decide_the_game);
    RUN(test_words_can_be_drawn);
    return TEST_RESULT();
}
