/*
 * Accepts connections, runs one thread per client plus a timer thread, and
 * reads operator commands. Protects shared state with one mutex and sends
 * events to clients.
 *
 * Threads:
 *   main          accepts connections and reads operator commands from stdin
 *   timer         tells the game when the fuse or the pause is over
 *   one per client reads the lines that client sends
 *
 * All shared state (the game and the client table) is protected by one mutex.
 * Messages are sent while holding it, so everybody sees them in the same order.
 * Sends never block: a client that cannot keep up is disconnected instead, so a
 * slow laptop cannot freeze the game.
 */

#include "game.h"
#include "linebuf.h"
#include "protocol.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define MAX_DISPLAYS 4
/* Extra slots for displays and for people who have not typed a name yet. */
#define MAX_CLIENTS (GAME_MAX_PLAYERS + MAX_DISPLAYS + 12)
#define TIMER_TICK_MS 20

typedef enum { CLIENT_NEW, CLIENT_PLAYER, CLIENT_DISPLAY } ClientKind;

typedef struct {
    bool used;
    int fd;
    ClientKind kind;
    int player; /* player id if kind == CLIENT_PLAYER */
} Client;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

/* Everything below is protected by `lock`. */
static Game game;
static Client clients[MAX_CLIENTS];
static unsigned armed_timer; /* timer_id the deadline belongs to */
static int64_t deadline_ms;
static uint64_t random_state;

static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* xorshift64; only ever called by the game, so the mutex protects it. */
static uint32_t random_number(void *context)
{
    uint64_t *state = context;
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    return (uint32_t)(*state >> 32);
}

static uint64_t random_seed(void)
{
    uint64_t seed = 0;
    FILE *file = fopen("/dev/urandom", "rb");

    if (file != NULL) {
        if (fread(&seed, sizeof seed, 1, file) != 1)
            seed = 0;
        fclose(file);
    }
    if (seed == 0)
        seed = ((uint64_t)time(NULL) << 16) ^ (uint64_t)getpid() ^ 1;
    return seed;
}

static void send_to(Client *client, const char *text, size_t length)
{
    if (length == 0)
        return;
    ssize_t sent = send(client->fd, text, length, MSG_DONTWAIT);
    if (sent != (ssize_t)length) {
        /* Its thread will see the end of the stream and clean up. */
        shutdown(client->fd, SHUT_RDWR);
    }
}

static void send_text(Client *client, const char *text)
{
    send_to(client, text, strlen(text));
}

/* Server console output, so the operator can follow the game. */
static void log_event(const Event *e)
{
    switch (e->type) {
    case EV_JOINED:
        printf("+ %s joined (%d players)\n", e->name, e->count);
        break;
    case EV_LEFT:
        printf("- %s left (%d players)\n", e->name, e->count);
        break;
    case EV_GAME_START:
        printf("Game started with %d players\n", e->count);
        break;
    case EV_ROUND_START:
        printf("Round %d (%d alive)\n", e->round, e->count);
        break;
    case EV_BOMB:
        printf("  %s has the bomb\n", e->name);
        break;
    case EV_BOOM:
        printf("  BOOM: %s is out\n", e->name);
        break;
    case EV_WINNER:
        printf("Winner: %s. Type 'start' to play again.\n", e->name);
        break;
    case EV_PASSED:
    case EV_WRONG:
    case EV_NOT_HOLDER:
        break;
    }
}

/* Delivers the events and picks up a new timer request. Call with lock held. */
static void dispatch(const EventList *events)
{
    char line[PROTOCOL_LINE_SIZE];

    for (int i = 0; i < events->count; i++) {
        const Event *event = &events->items[i];
        log_event(event);

        for (int c = 0; c < MAX_CLIENTS; c++) {
            if (!clients[c].used)
                continue;
            size_t length = 0;
            if (clients[c].kind == CLIENT_PLAYER)
                length = protocol_player_line(event, clients[c].player, line,
                                              sizeof line);
            else if (clients[c].kind == CLIENT_DISPLAY)
                length = protocol_display_line(event, line, sizeof line);
            send_to(&clients[c], line, length);
        }
    }

    if (game.timer_id != armed_timer) {
        armed_timer = game.timer_id;
        deadline_ms = now_ms() + game.timer_ms;
    }
}

/*
 * Fires the timer if it is due. This is also done before handling any input, so
 * a word that arrives after the fuse ran out never counts. Call with lock held.
 */
static void check_timer(void)
{
    if (game.timer_ms == 0 || now_ms() < deadline_ms)
        return;

    EventList events = {0};
    game_timer_expired(&game, armed_timer, &events);
    dispatch(&events);
}

static void *timer_thread(void *unused)
{
    const struct timespec tick = {0, TIMER_TICK_MS * 1000000L};
    (void)unused;

    for (;;) {
        nanosleep(&tick, NULL);
        pthread_mutex_lock(&lock);
        check_timer();
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

static int display_count(void)
{
    int count = 0;
    for (int c = 0; c < MAX_CLIENTS; c++)
        if (clients[c].used && clients[c].kind == CLIENT_DISPLAY)
            count++;
    return count;
}

/* The first line of a connection: a nickname, or the display greeting. */
static void handle_first_line(Client *client, const char *line)
{
    if (strcmp(line, PROTOCOL_DISPLAY_HELLO) == 0) {
        if (display_count() >= MAX_DISPLAYS) {
            shutdown(client->fd, SHUT_RDWR);
            return;
        }
        char snapshot[PROTOCOL_SNAPSHOT_SIZE];
        size_t length =
            protocol_display_snapshot(&game, snapshot, sizeof snapshot);
        client->kind = CLIENT_DISPLAY;
        send_to(client, snapshot, length);
        printf("Display connected\n");
        return;
    }

    EventList events = {0};
    int id = game_add_player(&game, line, &events);

    switch (id) {
    case GAME_ERR_BAD_NAME:
        send_text(client, "Use 1-15 letters, digits, _ or -. Nickname: ");
        return;
    case GAME_ERR_NAME_TAKEN:
        send_text(client, "That name is taken. Nickname: ");
        return;
    case GAME_ERR_FULL:
        send_text(client, "Sorry, the game is full.\r\n");
        shutdown(client->fd, SHUT_RDWR);
        return;
    case GAME_ERR_RUNNING:
        send_text(client, "A game is running. Join again when it is over.\r\n");
        shutdown(client->fd, SHUT_RDWR);
        return;
    default:
        break;
    }

    client->kind = CLIENT_PLAYER;
    client->player = id;
    dispatch(&events);
}

static void handle_line(Client *client, const char *line)
{
    check_timer();

    if (client->kind == CLIENT_NEW) {
        handle_first_line(client, line);
    } else if (client->kind == CLIENT_PLAYER) {
        EventList events = {0};
        game_input(&game, client->player, line, &events);
        dispatch(&events);
    }
    /* Displays only listen. */
}

static void disconnect(Client *client)
{
    EventList events = {0};

    check_timer();
    if (client->kind == CLIENT_PLAYER)
        game_remove_player(&game, client->player, &events);
    else if (client->kind == CLIENT_DISPLAY)
        printf("Display disconnected\n");

    client->used = false;
    close(client->fd);
    dispatch(&events);
}

static void *client_thread(void *argument)
{
    Client *client = argument;
    int fd = client->fd; /* does not change while this thread runs */
    LineBuffer buffer = {0};
    char chunk[256];

    for (;;) {
        ssize_t received = recv(fd, chunk, sizeof chunk, 0);
        if (received < 0 && errno == EINTR)
            continue;
        if (received <= 0)
            break;
        for (ssize_t i = 0; i < received; i++) {
            if (!linebuf_push(&buffer, (unsigned char)chunk[i]))
                continue;
            pthread_mutex_lock(&lock);
            handle_line(client, buffer.data);
            pthread_mutex_unlock(&lock);
        }
    }

    pthread_mutex_lock(&lock);
    disconnect(client);
    pthread_mutex_unlock(&lock);
    return NULL;
}

static void accept_client(int listener)
{
    int fd = accept(listener, NULL, NULL);
    if (fd < 0) {
        perror("accept");
        sleep(1); /* do not spin if we ran out of file descriptors */
        return;
    }

    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &yes, sizeof yes);

    pthread_mutex_lock(&lock);
    Client *client = NULL;
    for (int c = 0; c < MAX_CLIENTS && client == NULL; c++)
        if (!clients[c].used)
            client = &clients[c];

    if (client == NULL) {
        const char *full = "Server is full.\r\n";
        send(fd, full, strlen(full), MSG_DONTWAIT);
        close(fd);
    } else {
        client->used = true;
        client->fd = fd;
        client->kind = CLIENT_NEW;
        client->player = GAME_NOBODY;
        send_text(client, "Welcome to Hot Potato! Nickname: ");

        pthread_t thread;
        if (pthread_create(&thread, NULL, client_thread, client) != 0) {
            fprintf(stderr, "could not create a client thread\n");
            client->used = false;
            close(fd);
        } else {
            pthread_detach(thread);
        }
    }
    pthread_mutex_unlock(&lock);
}

/* Returns false when the operator wants to quit. */
static bool handle_command(const char *command)
{
    bool keep_running = true;

    pthread_mutex_lock(&lock);
    if (strcmp(command, "start") == 0) {
        EventList events = {0};
        switch (game_start(&game, &events)) {
        case GAME_START_OK:
            dispatch(&events);
            break;
        case GAME_START_ALREADY_RUNNING:
            printf("A game is already running.\n");
            break;
        case GAME_START_NOT_ENOUGH_PLAYERS:
            printf("Need at least 2 players.\n");
            break;
        }
    } else if (strcmp(command, "quit") == 0) {
        keep_running = false;
    } else if (command[0] != '\0') {
        printf("Commands: start, quit\n");
    }
    pthread_mutex_unlock(&lock);
    return keep_running;
}

static int open_listener(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }

    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);

    struct sockaddr_in address;
    memset(&address, 0, sizeof address);
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((uint16_t)port);

    if (bind(fd, (struct sockaddr *)&address, sizeof address) != 0) {
        perror("bind");
        close(fd);
        return -1;
    }
    if (listen(fd, 64) != 0) {
        perror("listen");
        close(fd);
        return -1;
    }
    return fd;
}

/* Reads a number in [min, max]. */
static bool parse_number(const char *text, double min, double max,
                         double *value)
{
    char *end;

    if (text == NULL)
        return false;
    *value = strtod(text, &end);
    return end != text && *end == '\0' && *value >= min && *value <= max;
}

static void usage(const char *program)
{
    fprintf(stderr,
            "usage: %s [--port N] [--fuse MIN MAX] [--pause SECONDS]\n"
            "  --port   TCP port, 0 picks a free one (default %d)\n"
            "  --fuse   shortest and longest fuse in seconds (default 10 30)\n"
            "  --pause  break between rounds in seconds (default 4)\n",
            program, HOTPOTATO_DEFAULT_PORT);
}

int main(int argc, char **argv)
{
    int port = HOTPOTATO_DEFAULT_PORT;
    GameConfig config = {10000, 30000, 4000};

    for (int i = 1; i < argc; i++) {
        double a, b;
        if (strcmp(argv[i], "--port") == 0 &&
            parse_number(argv[i + 1], 0, 65535, &a)) {
            port = (int)a;
            i += 1;
        } else if (strcmp(argv[i], "--fuse") == 0 &&
                   parse_number(argv[i + 1], 0.1, 3600, &a) &&
                   parse_number(argv[i + 2], a, 3600, &b)) {
            config.fuse_min_ms = (int)(a * 1000);
            config.fuse_max_ms = (int)(b * 1000);
            i += 2;
        } else if (strcmp(argv[i], "--pause") == 0 &&
                   parse_number(argv[i + 1], 0.1, 60, &a)) {
            config.pause_ms = (int)(a * 1000);
            i += 1;
        } else {
            usage(argv[0]);
            return strcmp(argv[i], "--help") == 0 ? 0 : 1;
        }
    }

    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGPIPE, SIG_IGN); /* a lost client must not kill the server */

    random_state = random_seed();
    game_init(&game, config, random_number, &random_state);

    int listener = open_listener(port);
    if (listener < 0)
        return 1;

    struct sockaddr_in bound;
    socklen_t bound_size = sizeof bound;
    if (getsockname(listener, (struct sockaddr *)&bound, &bound_size) == 0)
        port = ntohs(bound.sin_port);

    printf("Listening on port %d\n", port);
    printf("Players join with:  nc <IP of this computer> %d\n", port);
    printf("Commands: start, quit\n");

    pthread_t timer;
    if (pthread_create(&timer, NULL, timer_thread, NULL) != 0) {
        fprintf(stderr, "could not create the timer thread\n");
        return 1;
    }
    pthread_detach(timer);

    struct pollfd watched[2] = {
        {.fd = listener, .events = POLLIN},
        {.fd = STDIN_FILENO, .events = POLLIN},
    };
    LineBuffer console = {0};

    bool running = true;
    while (running) {
        if (poll(watched, 2, -1) < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            break;
        }
        if (watched[0].revents & POLLIN)
            accept_client(listener);
        if (watched[1].revents & (POLLIN | POLLHUP | POLLERR)) {
            char chunk[128];
            ssize_t count = read(STDIN_FILENO, chunk, sizeof chunk);
            if (count <= 0)
                watched[1].fd = -1; /* no console: keep serving */
            for (ssize_t i = 0; i < count && running; i++)
                if (linebuf_push(&console, (unsigned char)chunk[i]))
                    running = handle_command(console.data);
        }
    }

    /* Leaving main ends all threads and closes all sockets. */
    printf("Bye\n");
    return 0;
}
