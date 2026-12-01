/*
 * Tests the line buffer, player messages and banner drawing. Checks that the
 * display view matches the game and ignores garbage.
 */

#include "linebuf.h"
#include "protocol.h"
#include "view.h"

#include "test.h"

/* Pushes a string and returns how many lines came out; keeps the last one. */
static int feed(LineBuffer *buffer, const char *bytes, char *last)
{
    int lines = 0;
    for (; *bytes != '\0'; bytes++) {
        if (linebuf_push(buffer, (unsigned char)*bytes)) {
            strcpy(last, buffer->data);
            lines++;
        }
    }
    return lines;
}

static void test_linebuf_split_and_joined(void)
{
    LineBuffer buffer = {0};
    char line[LINEBUF_SIZE] = "";

    CHECK(feed(&buffer, "mal", line) == 0);
    CHECK(feed(&buffer, "loc\n", line) == 1);
    CHECK_STR(line, "malloc");
    CHECK(feed(&buffer, "one\ntwo\r\nthr", line) == 2);
    CHECK_STR(line, "two");
}

static void test_linebuf_cleans_input(void)
{
    LineBuffer buffer = {0};
    char line[LINEBUF_SIZE] = "";

    CHECK(feed(&buffer, "socx\bket\r\n", line) == 1);
    CHECK_STR(line, "socket");
    /* telnet: IAC DO ECHO, then IAC NOP */
    CHECK(feed(&buffer, "\xff\xfd\x01" "bi\xff\xf1nd\n", line) == 1);
    CHECK_STR(line, "bind");
}

static void test_linebuf_drops_long_lines(void)
{
    LineBuffer buffer = {0};
    char line[LINEBUF_SIZE] = "";

    for (int i = 0; i < 1000; i++)
        CHECK(!linebuf_push(&buffer, 'a'));
    CHECK(!linebuf_push(&buffer, '\n'));
    CHECK(feed(&buffer, "ok\n", line) == 1);
    CHECK_STR(line, "ok");
}

static void test_player_lines(void)
{
    char line[PROTOCOL_LINE_SIZE];
    Event bomb = {.type = EV_BOMB, .player = 2, .name = "ana",
                  .word = "socket"};
    Event passed = {.type = EV_PASSED, .player = 2, .other = 3,
                    .name = "ana", .other_name = "marta"};

    protocol_player_line(&bomb, 2, line, sizeof line);
    char banner[BANNER_SIZE];
    CHECK(banner_render("socket", banner, sizeof banner) > 0);
    CHECK(strstr(line, banner) != NULL);
    CHECK(strstr(line, "socket") == NULL); /* nothing to copy and paste */
    protocol_player_line(&bomb, 1, line, sizeof line);
    CHECK_STR(line, "ana has the bomb\r\n"); /* the word stays private */
    protocol_player_line(&passed, 2, line, sizeof line);
    CHECK_STR(line, "passed to marta\r\n");
    CHECK(protocol_player_line(&passed, 1, line, sizeof line) == 0);
}

static void test_banner(void)
{
    char banner[BANNER_SIZE];

    CHECK(banner_render("il", banner, sizeof banner) > 0);
    CHECK_STR(banner, "    ##### #     \r\n"
                      "      #   #     \r\n"
                      "      #   #     \r\n"
                      "      #   #     \r\n"
                      "    ##### ##### \r\n");
    CHECK(banner_render("abcdefghijkl", banner, sizeof banner) > 0);
    CHECK(banner_render("abcdefghijklm", banner, sizeof banner) == 0);
    CHECK(banner_render("A", banner, sizeof banner) == 0);
    CHECK(banner_render("", banner, sizeof banner) == 0);
    CHECK(banner_render("il", banner, 10) == 0);
}

static uint32_t zero(void *context)
{
    (void)context;
    return 0;
}

/* The display must end up with the same state as the game. */
static void apply_all(View *view, char *text)
{
    for (char *line = strtok(text, "\n"); line; line = strtok(NULL, "\n"))
        view_apply(view, line);
}

static void check_same(const View *view, const Game *game)
{
    for (int i = 0; i < GAME_MAX_PLAYERS; i++) {
        CHECK(view->players[i].used == game->players[i].used);
        if (game->players[i].used) {
            CHECK_STR(view->players[i].name, game->players[i].name);
            CHECK(view->players[i].status == game->players[i].status);
        }
    }
    CHECK(view->running == (game->phase != PHASE_LOBBY));
    CHECK(view->holder == game->holder);
}

static void send_events(View *view, EventList *events)
{
    char line[PROTOCOL_LINE_SIZE];
    for (int i = 0; i < events->count; i++)
        if (protocol_display_line(&events->items[i], line, sizeof line) > 0)
            apply_all(view, line);
    events->count = 0;
}

static void test_view_follows_game(void)
{
    const GameConfig config = {10, 20, 5};
    Game game;
    View view;
    EventList events = {0};
    game_init(&game, config, zero, NULL);
    view_reset(&view);

    game_add_player(&game, "ana", &events);
    game_add_player(&game, "ben", &events);
    game_add_player(&game, "cat", &events);
    send_events(&view, &events);
    check_same(&view, &game);

    game_start(&game, &events);
    send_events(&view, &events);
    check_same(&view, &game);

    game_input(&game, game.holder, game.word, &events);
    send_events(&view, &events);
    check_same(&view, &game);

    game_timer_expired(&game, game.timer_id, &events);
    send_events(&view, &events);
    check_same(&view, &game);

    /* A display that connects now gets the same picture. */
    View late;
    char snapshot[PROTOCOL_SNAPSHOT_SIZE];
    view_reset(&late);
    protocol_display_snapshot(&game, snapshot, sizeof snapshot);
    apply_all(&late, snapshot);
    check_same(&late, &game);

    game_timer_expired(&game, game.timer_id, &events);
    send_events(&view, &events);
    check_same(&view, &game);

    game_timer_expired(&game, game.timer_id, &events);
    send_events(&view, &events);
    check_same(&view, &game);
    CHECK(view.winner != GAME_NOBODY);
}

static void test_view_ignores_garbage(void)
{
    View view;
    view_reset(&view);
    const char *const lines[] = {
        "",          "HELLO",        "BOMB 3",      "BOMB -1",
        "PASS 0 99", "PLAYER 999 a alive",          "PLAYER x",
        "ROUND",     "BOOM 100000",
    };

    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; i++)
        CHECK(view_apply(&view, lines[i]).type == VIEW_IGNORED);
}

int main(void)
{
    RUN(test_linebuf_split_and_joined);
    RUN(test_linebuf_cleans_input);
    RUN(test_linebuf_drops_long_lines);
    RUN(test_banner);
    RUN(test_player_lines);
    RUN(test_view_follows_game);
    RUN(test_view_ignores_garbage);
    return TEST_RESULT();
}
