/*
 * Starts the real server and plays a full game with 40 simulated players.
 * Checks joining errors, explosions, the winner and a clean shutdown.
 *
 * usage: test_e2e PATH_TO_SERVER
 */

#include "banner.h"
#include "linebuf.h"
#include "view.h"
#include "words.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define PLAYERS 40
#define LEAVERS 2
#define WRONG_ANSWERS 3
#define MAX_WORDS 128
#define TEXT_SIZE 8192
#define WAIT_MS 5000
#define GAME_SECONDS 60

typedef struct {
    int fd; /* -1 once the player has left */
    size_t length;
    char text[TEXT_SIZE]; /* the most recent bytes received */
} Client;

/* What a player receives for each word, used to "read" the large letters. */
static char drawings[MAX_WORDS][BANNER_SIZE + 8];
static pid_t server_pid = -1;

static void fail(const char *what)
{
    fprintf(stderr, "FAIL: %s\n", what);
    if (server_pid > 0)
        kill(server_pid, SIGKILL);
    exit(1);
}

static void send_line(const Client *client, const char *line, const char *end)
{
    char out[64];
    int length = snprintf(out, sizeof out, "%s%s", line, end);

    if (send(client->fd, out, (size_t)length, 0) != length)
        fail("send");
}

static void connect_client(Client *client, int port, const char *first_line)
{
    struct sockaddr_in address;

    memset(&address, 0, sizeof address);
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons((uint16_t)port);

    client->length = 0;
    client->text[0] = '\0';
    client->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (client->fd < 0 || connect(client->fd, (struct sockaddr *)&address,
                                  sizeof address) != 0)
        fail("connect");
    send_line(client, first_line, "\n");
}

/* Reads once. Returns false at the end of the stream. */
static bool read_client(Client *client)
{
    /* Forget old text when the buffer is getting full. */
    if (client->length > TEXT_SIZE / 2) {
        size_t keep = TEXT_SIZE / 4;
        memmove(client->text, client->text + client->length - keep, keep);
        client->length = keep;
    }

    ssize_t received = recv(client->fd, client->text + client->length,
                            TEXT_SIZE - 1 - client->length, 0);
    if (received <= 0)
        return false;
    client->length += (size_t)received;
    client->text[client->length] = '\0';
    return true;
}

/* Waits until the client has received `expected`. */
static void expect(Client *client, const char *expected)
{
    while (strstr(client->text, expected) == NULL) {
        struct pollfd watched = {.fd = client->fd, .events = POLLIN};
        if (poll(&watched, 1, WAIT_MS) <= 0 || !read_client(client)) {
            fprintf(stderr, "missing \"%s\" in:\n%s\n", expected,
                    client->text);
            fail("expected text did not arrive");
        }
    }
}

/* The word the client is being asked for, or NULL. */
static const char *asked_word(const Client *client)
{
    for (size_t i = 0; i < words_count(); i++)
        if (strstr(client->text, drawings[i]) != NULL)
            return words_get(i);
    return NULL;
}

/* Starts the server and returns the port it listens on. */
static int start_server(const char *path, int *console, int *log_output)
{
    int in[2];
    int out[2];

    if (pipe(in) != 0 || pipe(out) != 0)
        fail("pipe");
    server_pid = fork();
    if (server_pid < 0)
        fail("fork");
    if (server_pid == 0) {
        dup2(in[0], STDIN_FILENO);
        dup2(out[1], STDOUT_FILENO);
        close(in[0]);
        close(in[1]);
        close(out[0]);
        close(out[1]);
        execl(path, path, "--port", "0", "--fuse", "0.2", "0.4", "--pause",
              "0.1", (char *)NULL);
        perror("execl");
        _exit(127);
    }
    close(in[0]);
    close(out[1]);
    *console = in[1];
    *log_output = out[0];

    LineBuffer line = {0};
    unsigned char byte;
    while (read(out[0], &byte, 1) == 1) {
        int port;
        if (linebuf_push(&line, byte) &&
            sscanf(line.data, "Listening on port %d", &port) == 1)
            return port;
    }
    fail("the server did not start");
    return 0;
}

static void player_name(int index, char *out, size_t size)
{
    if (index == 0)
        snprintf(out, size, "marta");
    else
        snprintf(out, size, "p%d", index);
}

int main(int argc, char **argv)
{
    static Client players[PLAYERS];
    static Client screen;
    static Client twin;
    static Client late;

    if (argc != 2 || words_count() > MAX_WORDS)
        fail("usage: test_e2e PATH_TO_SERVER");
    signal(SIGPIPE, SIG_IGN);

    for (size_t i = 0; i < words_count(); i++) {
        char banner[BANNER_SIZE];
        banner_render(words_get(i), banner, sizeof banner);
        snprintf(drawings[i], sizeof drawings[i], ":\r\n\r\n%s\r\n", banner);
    }

    int console;
    int log_output;
    int port = start_server(argv[1], &console, &log_output);

    connect_client(&screen, port, "DISPLAY");

    /* Nicknames: taken, invalid, and a Windows style line ending. */
    connect_client(&players[0], port, "marta");
    expect(&players[0], "Welcome marta");
    connect_client(&twin, port, "Marta");
    expect(&twin, "taken");
    send_line(&twin, "bad name", "\n");
    expect(&twin, "1-15 letters");
    send_line(&twin, "twin", "\r\n");
    expect(&twin, "Welcome twin");
    close(twin.fd);
    expect(&players[0], "twin left");

    for (int i = 1; i < PLAYERS; i++) {
        char name[16];
        char welcome[32];
        player_name(i, name, sizeof name);
        snprintf(welcome, sizeof welcome, "Welcome %s!", name);
        connect_client(&players[i], port, name);
        expect(&players[i], welcome);
    }

    if (write(console, "start\n", 6) != 6)
        fail("start");

    /* Nobody can join a running game. */
    expect(&players[0], "NEW GAME");
    connect_client(&late, port, "late");
    expect(&late, "A game is running");
    close(late.fd);

    View view;
    LineBuffer screen_line = {0};
    view_reset(&view);

    int passes = 0;
    int wrong = 0;
    int booms = 0;
    bool won = false;
    bool left = false;
    time_t give_up = time(NULL) + GAME_SECONDS;

    while (!won) {
        /* The players, then the display, then the server log. */
        struct pollfd watched[PLAYERS + 2];
        for (int i = 0; i < PLAYERS; i++)
            watched[i] = (struct pollfd){.fd = players[i].fd, .events = POLLIN};
        watched[PLAYERS] = (struct pollfd){.fd = screen.fd, .events = POLLIN};
        watched[PLAYERS + 1] =
            (struct pollfd){.fd = log_output, .events = POLLIN};

        if (time(NULL) > give_up)
            fail("the game never ended");
        if (poll(watched, PLAYERS + 2, 1000) < 0)
            fail("poll");

        /* Keep reading the server log so that it never blocks. */
        if (watched[PLAYERS + 1].revents & POLLIN) {
            char ignored[1024];
            if (read(log_output, ignored, sizeof ignored) <= 0)
                fail("the server stopped");
        }

        if (watched[PLAYERS].revents & POLLIN) {
            char chunk[1024];
            ssize_t received = recv(screen.fd, chunk, sizeof chunk, 0);
            if (received <= 0)
                fail("display disconnected");
            for (ssize_t i = 0; i < received; i++) {
                if (!linebuf_push(&screen_line, (unsigned char)chunk[i]))
                    continue;
                ViewEventType type = view_apply(&view, screen_line.data).type;
                if (type == VIEW_BOOM)
                    booms++;
                else if (type == VIEW_WIN)
                    won = true;
            }
        }

        for (int i = 0; i < PLAYERS; i++) {
            Client *player = &players[i];
            if (player->fd < 0 || !(watched[i].revents & POLLIN))
                continue;
            if (!read_client(player))
                fail("the server closed a player connection");
            const char *word = asked_word(player);
            if (word == NULL)
                continue;
            player->length = 0; /* answer each word only once */
            player->text[0] = '\0';
            usleep(2000);
            if (wrong < WRONG_ANSWERS) {
                send_line(player, "wrong", "\n"); /* must give a new word */
                wrong++;
            } else {
                send_line(player, word, "\n");
                passes++;
            }
        }

        /* Some players leave in the middle of the game. */
        if (!left && passes > 10) {
            for (int i = PLAYERS - LEAVERS; i < PLAYERS; i++) {
                close(players[i].fd);
                players[i].fd = -1;
            }
            left = true;
        }
    }

    if (wrong != WRONG_ANSWERS || passes <= 10)
        fail("not enough answers");
    if (booms < PLAYERS - 1 - LEAVERS || booms > PLAYERS - 1)
        fail("wrong number of explosions");

    Client *champion = NULL;
    for (int i = 0; i < PLAYERS; i++) {
        char name[16];
        player_name(i, name, sizeof name);
        if (strcmp(name, view.winner_name) == 0)
            champion = &players[i];
    }
    if (champion == NULL || champion->fd < 0)
        fail("unknown winner");
    expect(champion, "YOU WIN");

    if (write(console, "quit\n", 5) != 5)
        fail("quit");
    char ignored[1024];
    while (read(log_output, ignored, sizeof ignored) > 0)
        ;
    int status;
    if (waitpid(server_pid, &status, 0) != server_pid || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0)
        fail("the server did not exit cleanly");

    printf("ok: %d players, %d passes, %d booms, winner %s\n", PLAYERS, passes,
           booms, view.winner_name);
    return 0;
}
