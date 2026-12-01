<!--
Explains how to build and play the game and what its rules are. Also
documents the threads, source files and display protocol.
-->
# Hot Potato

A hot potato game that the whole class plays at the same time. Players join from
their laptop with `nc`. One player has the bomb and a C word on their screen,
drawn in large letters; typing it correctly passes the bomb to a random player. The fuse is random and
secret. Whoever holds the bomb when it explodes is out. The last player wins.

Group: Diego Curiel Montes de Oca, Diego Fernández de Castro,
Jonasz Wincenty Diwersy, Moksh Shivnani Abhichandani.

## Build

Needs macOS or Linux, a C compiler, CMake 3.16 or newer and Git. If raylib is not
installed, CMake downloads it (needs internet the first time).

```sh
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

On Ubuntu the display also needs:

```sh
sudo apt-get install libgl1-mesa-dev libx11-dev libxrandr-dev \
  libxinerama-dev libxcursor-dev libxi-dev
```

To build without the display, add `-DHOTPOTATO_DISPLAY=OFF` to the first command.

## Play

1. Start the server. It prints the command players need; fill in the IP address of
   that computer (macOS: `ipconfig getifaddr en0`, Linux: `hostname -I`).

   ```sh
   ./build/hotpotato_server
   ```

2. Start the projector screen, on the same computer or another one. Press `F`
   for fullscreen.

   ```sh
   # server on this computer; the last value is the address shown to players
   ./build/hotpotato_display 127.0.0.1 5555 192.168.1.20
   # server elsewhere
   ./build/hotpotato_display 192.168.1.20
   ```

3. Everyone joins and types a nickname:

   ```sh
   nc 192.168.1.20 5555
   ```

   Windows has no `nc` by default. Use `ncat` (comes with Nmap) or enable the
   Telnet client and run `telnet 192.168.1.20 5555`.

4. Type `start` in the server terminal. Type it again for another game.
   `quit` stops the server.

Server options: `--port N`, `--fuse MIN MAX` and `--pause SECONDS`
(defaults: 5555, 10 to 30 seconds, 4 seconds).

Before the presentation, test on the classroom network: some Wi-Fi networks
block connections between laptops. A phone hotspot or own router avoids this.
The computer running the server may also ask to allow incoming connections.

## Rules

- A game needs at least 2 players, at most 64.
- Nicknames are 1-15 letters, digits, `_` or `-`, and must be unique.
- The fuse starts with the round and keeps burning while the bomb is passed.
- A wrong word keeps the bomb and gives a new word. Upper and lower case are
  both accepted.
- The word cannot be copied and pasted: it is drawn with `#` characters.
- Nobody can join during a game. They can connect again when it is over.
- Eliminated players stay connected and watch.
- A player who disconnects is out. If they had the bomb, it moves to somebody
  else.

## How it works

Client/server over TCP. The server owns the whole game, so clients can only send
text and cannot change the state. The word is only sent as a drawing. (A
program written to read the drawing could still cheat.)

TCP delivers the bytes of one connection reliably and in order. The order
between different players is decided by the server, in the order it handles their
lines. Since TCP is a byte stream, both programs collect bytes until a full line
has arrived.

### Threads

| Thread         | Job                                       |
|----------------|-------------------------------------------|
| main           | accepts connections, reads operator input |
| timer          | ends the fuse and the pause between rounds |
| one per client | reads that client's lines                 |

One mutex protects the game and the client table. Sends happen while it is held,
so all clients see events in the same order, and never block: a client whose
buffer is full is disconnected. The expired fuse is checked before every input,
so a late word never counts.

### Source files

Headers are in `include/`, C files in `src/` and `tests/`.

| File              | Content                                           |
|-------------------|---------------------------------------------------|
| `src/game.c`      | rules, with no sockets, threads or clock          |
| `src/words.c`     | the C words                                       |
| `src/banner.c`    | draws a word in large letters                     |
| `src/server.c`    | sockets, threads, mutex, timer                    |
| `src/protocol.c`  | game events to text lines                         |
| `src/linebuf.c`   | byte stream to lines                              |
| `src/view.c`      | display state built from the server's lines       |
| `src/display.c`   | raylib drawing and the display's connection       |
| `tests/`          | unit tests and an end to end test with 40 players |

### Display protocol

The display connects and sends `DISPLAY`. The server then sends one event per
line. `id` is a player number.

| Line                      | Meaning                                       |
|---------------------------|-----------------------------------------------|
| `RESET`                   | forget everything, the current state follows  |
| `PLAYER id name status`   | a player (`waiting`, `alive` or `out`)        |
| `LEAVE id`                | a player disconnected                         |
| `START`                   | new game, everybody is alive                  |
| `ROUND n`                 | round `n` begins                              |
| `BOMB id`                 | this player holds the bomb                    |
| `PASS from to`            | the bomb is passed                            |
| `WRONG id`                | wrong word                                    |
| `BOOM id`                 | this player exploded                          |
| `WIN id`                  | this player won                               |
