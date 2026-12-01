/*
 * Connects to the server as a projector client and draws the game with raylib.
 * Handles animations, fullscreen and reconnecting.
 *
 * usage: hotpotato_display [server] [port] [address shown to players]
 * keys:  F toggles fullscreen, Esc quits
 */

#include "linebuf.h"
#include "protocol.h"
#include "view.h"

#include <raylib.h>

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netdb.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define PASS_TIME 0.35f
#define BOOM_TIME 1.6f
#define WRONG_TIME 0.4f
#define RECONNECT_TIME 2.0

typedef struct {
    int fd; /* -1 while disconnected */
    bool connecting;
    LineBuffer buffer;
    double retry_at;
} Connection;

typedef struct {
    float pass; /* seconds left of each animation */
    int pass_from;
    int pass_to;
    float boom;
    int boom_player;
    float wrong;
    int wrong_player;
} Effects;

/* ---------------------------------------------------------------- network */

static void net_close(Connection *c)
{
    if (c->fd >= 0)
        close(c->fd);
    c->fd = -1;
    c->connecting = false;
    c->retry_at = GetTime() + RECONNECT_TIME;
}

/* Starts connecting without blocking the window. */
static void net_open(Connection *c, const struct addrinfo *server)
{
    c->buffer = (LineBuffer){0};
    c->fd = socket(server->ai_family, server->ai_socktype,
                   server->ai_protocol);
    if (c->fd < 0 || fcntl(c->fd, F_SETFL, O_NONBLOCK) != 0) {
        net_close(c);
        return;
    }
    if (connect(c->fd, server->ai_addr, server->ai_addrlen) != 0 &&
        errno != EINPROGRESS) {
        net_close(c);
        return;
    }
    c->connecting = true;
}

static void apply_line(View *view, Effects *fx, const char *line)
{
    ViewEvent event = view_apply(view, line);

    switch (event.type) {
    case VIEW_PASSED:
        fx->pass = PASS_TIME;
        fx->pass_from = event.from;
        fx->pass_to = event.to;
        break;
    case VIEW_WRONG:
        fx->wrong = WRONG_TIME;
        fx->wrong_player = event.from;
        break;
    case VIEW_BOOM:
        fx->boom = BOOM_TIME;
        fx->boom_player = event.from;
        fx->pass = 0;
        break;
    case VIEW_IGNORED:
    case VIEW_CHANGED:
    case VIEW_WIN:
        break;
    }
}

static void net_update(Connection *c, const struct addrinfo *server,
                       View *view, Effects *fx)
{
    if (c->fd < 0) {
        if (GetTime() >= c->retry_at)
            net_open(c, server);
        return;
    }

    if (c->connecting) {
        const char *hello = PROTOCOL_DISPLAY_HELLO "\n";
        ssize_t sent = send(c->fd, hello, strlen(hello), 0);
        if (sent == (ssize_t)strlen(hello))
            c->connecting = false;
        else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != ENOTCONN)
            net_close(c);
        return;
    }

    char chunk[1024];
    for (;;) {
        ssize_t received = recv(c->fd, chunk, sizeof chunk, 0);
        if (received > 0) {
            for (ssize_t i = 0; i < received; i++)
                if (linebuf_push(&c->buffer, (unsigned char)chunk[i]))
                    apply_line(view, fx, c->buffer.data);
        } else {
            if (received == 0 || (errno != EAGAIN && errno != EWOULDBLOCK))
                net_close(c);
            return;
        }
    }
}

/* ---------------------------------------------------------------- drawing */

static void text_centered(const char *text, float x, float y, int size,
                          Color color)
{
    DrawText(text, (int)x - MeasureText(text, size) / 2, (int)y - size / 2,
             size, color);
}

/* Players are drawn as a grid of cards, in id order. */
static int layout_cards(const View *view, Rectangle area,
                        Rectangle cards[GAME_MAX_PLAYERS])
{
    int count = 0;
    for (int i = 0; i < GAME_MAX_PLAYERS; i++)
        if (view->players[i].used)
            count++;
    if (count == 0)
        return 0;

    /* Cards look best about three times as wide as high. */
    int columns =
        (int)ceilf(sqrtf((float)count * area.width / (area.height * 3.0f)));
    if (columns < 1)
        columns = 1;
    int rows = (count + columns - 1) / columns;

    float width = area.width / (float)columns;
    float height = fminf(area.height / (float)rows, width * 0.45f);
    float top = area.y + (area.height - height * (float)rows) / 2;

    int n = 0;
    for (int i = 0; i < GAME_MAX_PLAYERS; i++) {
        if (!view->players[i].used)
            continue;
        cards[i] = (Rectangle){area.x + (float)(n % columns) * width + 6,
                               top + (float)(n / columns) * height + 6,
                               width - 12, height - 12};
        n++;
    }
    return count;
}

static Vector2 center_of(Rectangle r)
{
    return (Vector2){r.x + r.width / 2, r.y + r.height / 2};
}

static void draw_bomb(Vector2 at, float radius)
{
    float flicker = 1.0f + 0.35f * sinf((float)GetTime() * 25.0f);
    Vector2 tip = {at.x + radius * 1.25f, at.y - radius * 1.35f};

    DrawCircleV(at, radius * 1.12f, RAYWHITE);
    DrawCircleV(at, radius, BLACK);
    DrawCircle((int)(at.x - radius * 0.35f), (int)(at.y - radius * 0.35f),
               radius * 0.2f, GRAY);
    DrawLineEx((Vector2){at.x + radius * 0.6f, at.y - radius * 0.6f}, tip,
               radius * 0.2f, BEIGE);
    DrawCircleV(tip, radius * 0.3f * flicker, ORANGE);
    DrawCircleV(tip, radius * 0.15f * flicker, YELLOW);
}

static void draw_card(const View *view, const Effects *fx, int id, Rectangle r)
{
    const Player *player = &view->players[id];
    bool holder = view->holder == id && fx->pass <= 0;
    Color fill = {45, 52, 76, 255};
    Color text = RAYWHITE;

    if (player->status == STATUS_OUT) {
        fill = (Color){40, 40, 44, 255};
        text = GRAY;
    } else if (holder) {
        float pulse = 0.5f + 0.5f * sinf((float)GetTime() * 8.0f);
        fill = (Color){(unsigned char)(170 + 60 * pulse), 50, 40, 255};
    } else if (player->status == STATUS_WAITING && view->running) {
        text = LIGHTGRAY;
        fill = (Color){32, 36, 52, 255};
    }

    if (fx->wrong > 0 && fx->wrong_player == id)
        r.x += 8.0f * sinf(fx->wrong * 70.0f);

    DrawRectangleRounded(r, 0.25f, 8, fill);

    int size = (int)(r.height * 0.4f);
    while (size > 10 && MeasureText(player->name, size) > (int)r.width - 16)
        size -= 2;
    Vector2 middle = center_of(r);
    text_centered(player->name, middle.x, middle.y, size, text);

    if (player->status == STATUS_OUT) {
        DrawLineEx((Vector2){r.x + 8, r.y + 8},
                   (Vector2){r.x + r.width - 8, r.y + r.height - 8}, 4,
                   Fade(RED, 0.7f));
        DrawLineEx((Vector2){r.x + 8, r.y + r.height - 8},
                   (Vector2){r.x + r.width - 8, r.y + 8}, 4, Fade(RED, 0.7f));
    }
}

static void draw_screen(const View *view, const Effects *fx, bool connected,
                        const char *join_text)
{
    float width = (float)GetScreenWidth();
    float height = (float)GetScreenHeight();
    int big = (int)(height * 0.09f);
    int small = (int)(height * 0.045f);

    ClearBackground((Color){18, 20, 32, 255});
    text_centered("HOT POTATO", width / 2, height * 0.07f, big, ORANGE);

    if (view->running)
        text_centered(TextFormat("Round %d", view->round), width / 2,
                      height * 0.15f, small, RAYWHITE);
    else
        text_centered(join_text, width / 2, height * 0.15f, small, SKYBLUE);

    Rectangle area = {20, height * 0.20f, width - 40, height * 0.68f};
    Rectangle cards[GAME_MAX_PLAYERS];
    int count = layout_cards(view, area, cards);

    for (int i = 0; i < GAME_MAX_PLAYERS; i++)
        if (view->players[i].used)
            draw_card(view, fx, i, cards[i]);

    if (count == 0)
        text_centered("Waiting for players...", width / 2, height / 2, small,
                      GRAY);

    /* The bomb: flying between two cards, or sitting on the holder. */
    float radius = fmaxf(12.0f, height * 0.025f);
    if (fx->pass > 0 && view->players[fx->pass_from].used &&
        view->players[fx->pass_to].used) {
        float t = 1.0f - fx->pass / PASS_TIME;
        Vector2 a = center_of(cards[fx->pass_from]);
        Vector2 b = center_of(cards[fx->pass_to]);
        Vector2 at = {a.x + (b.x - a.x) * t,
                      a.y + (b.y - a.y) * t - sinf(t * PI) * height * 0.15f};
        draw_bomb(at, radius * 1.4f);
    } else if (view->holder != GAME_NOBODY &&
               view->players[view->holder].used) {
        Rectangle r = cards[view->holder];
        draw_bomb((Vector2){r.x + r.width - radius, r.y + radius}, radius);
    }

    if (view->running)
        text_centered(join_text, width / 2, height * 0.94f, small / 2 + 6,
                      GRAY);

    if (fx->boom > 0 && view->players[fx->boom_player].used) {
        float t = 1.0f - fx->boom / BOOM_TIME;
        Vector2 at = center_of(cards[fx->boom_player]);
        float size = height * (0.1f + 0.7f * t);
        DrawCircleV(at, size, Fade(RED, 0.6f * (1 - t)));
        DrawCircleV(at, size * 0.65f, Fade(ORANGE, 0.7f * (1 - t)));
        DrawCircleV(at, size * 0.35f, Fade(YELLOW, 0.8f * (1 - t)));
        text_centered("BOOM!", width / 2, height / 2, big * 2, RAYWHITE);
        text_centered(TextFormat("%s is out",
                                 view->players[fx->boom_player].name),
                      width / 2, height / 2 + (float)big * 1.7f, big,
                      RAYWHITE);
    } else if (view->winner != GAME_NOBODY && !view->running) {
        Rectangle banner = {0, height * 0.78f, width, height * 0.18f};
        DrawRectangleRec(banner, GOLD);
        text_centered(TextFormat("%s WINS!", view->winner_name), width / 2,
                      banner.y + banner.height / 2, big, BLACK);
    }

    if (!connected) {
        DrawRectangle(0, 0, (int)width, (int)height, Fade(BLACK, 0.75f));
        text_centered("Connecting to the server...", width / 2, height / 2,
                      small, RAYWHITE);
    }
}

/* ------------------------------------------------------------------- main */

int main(int argc, char **argv)
{
    const char *host = argc > 1 ? argv[1] : "127.0.0.1";
    char port[16];
    snprintf(port, sizeof port, "%d", HOTPOTATO_DEFAULT_PORT);
    if (argc > 2)
        snprintf(port, sizeof port, "%s", argv[2]);

    if (argc > 4 || strcmp(host, "--help") == 0) {
        fprintf(stderr, "usage: %s [server] [port] [address shown]\n", argv[0]);
        return argc > 4 ? 1 : 0;
    }

    struct addrinfo hints;
    struct addrinfo *server;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    int error = getaddrinfo(host, port, &hints, &server);
    if (error != 0) {
        fprintf(stderr, "%s: %s\n", host, gai_strerror(error));
        return 1;
    }

    /* Pass the third argument when the server address above is 127.0.0.1. */
    const char *shown = argc > 3 ? argv[3] : host;
    char join_text[320];
    snprintf(join_text, sizeof join_text, "Join:  nc %s %s", shown, port);

    signal(SIGPIPE, SIG_IGN);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT |
                   FLAG_MSAA_4X_HINT);
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(1280, 720, "Hot Potato");
    if (!IsWindowReady()) {
        fprintf(stderr, "could not open a window\n");
        return 1;
    }
    SetTargetFPS(60);

    Connection connection = {.fd = -1};
    View view;
    Effects fx = {0};
    view_reset(&view);

    while (!WindowShouldClose()) {
        net_update(&connection, server, &view, &fx);

        float elapsed = GetFrameTime();
        fx.pass = fmaxf(0, fx.pass - elapsed);
        fx.boom = fmaxf(0, fx.boom - elapsed);
        fx.wrong = fmaxf(0, fx.wrong - elapsed);

        if (IsKeyPressed(KEY_F))
            ToggleBorderlessWindowed();

        BeginDrawing();
        draw_screen(&view, &fx,
                    connection.fd >= 0 && !connection.connecting, join_text);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
