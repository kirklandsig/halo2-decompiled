# Native library calls

The other library calls of the game: its films, the compressed blocks, the allocator over the network's page heap, and
the start-up values of the physics. Each public entry has the spelling and the calling convention that a caller in the
game emits. The definitions are C99.

## The files

| Files | What they do |
| --- | --- |
| `movie.c`, `film_file.h`, `movie_decoder.h` | the film player; the reader of a film's file; the decoder, loaded by name as the game runs |
| `blocks.c`, `checksum.c`, `encode.c`, `format.h` | the reader of compressed blocks, their checksum, the writer, and what they share |
| `pages.c` | the allocator over the network's page heap |
| `startup.c` | the physics' start-up values |
| `film_decoder_build.sh` | builds the films' decoder for Windows, Linux and Android from FFmpeg's release archive |
| `test.py`, `movie_test.py`, `startup_test.py`, `movie_*_test.*`, `checks.h` | the tests |

## Physics start-up

The port loads the physics library's start-up values from the player's own executable. Set `HALO2_PORT_XBE` to select
the file explicitly. Otherwise the loader opens `default.xbe` at the root of `HALO2_PORT_DRIVE_D`; the case of that
name's letters does not matter, as in the runtime's names. Without the values the menus work and the game stops as the
first level or match begins. So the loader keeps why it has none (no such file, one that does not open, or one it cannot
read), `port_startup_values_missing()` answers it, and `port/link/data_folder.c` tells the player at the start, in a
message window where nobody reads a terminal. It reads the section table at process start and applies the update after
all file reads succeed. [Public executable format](https://xboxdevwiki.net/Xbe#Sections)

## Tests

    python3 port/library/test.py

Run `port/library/test.py` with Python 3. It uses the port's clang game command for the fixtures, C99 for the host
objects, and a 32-bit native link. Its default inputs come from `port/`. The `--port-base` option selects another port
snapshot. Build products and the per-check log go under `build/port/library/`.

The tests compare native definitions with names emitted by the game objects. They exercise the real movie registration
and cleanup with the player linked in, the game's pool callbacks and decoder at both levels, and its real derived
allocator and page bitmap. Hand-built containers also test the reader independently of the writer. They cover dynamic
trees, a match across the full history window, short buffers, malformed data and exact checksum values. The allocator
fixture constructs the private holder in its declaring translation unit and calls the public interface from a second
game object, as the game does.

[The film tests](docs/movies.md#the-tests) write their own films and keep their own time. The start-up fixtures generate
their own executable sections; setting `HALO2_PORT_XBE` also enables a pass-or-fail test with the player's own
executable. No other setting of yours reaches a fixture, so a test cannot write in a player's folders.
`port/link/library_windows_test.py` runs the same tests as Windows programs.

## Where the rest is

| Page | What it has |
| --- | --- |
| [Movies](docs/movies.md) | the game's eleven film calls; [The record](docs/movies.md#the-record), [The clock](docs/movies.md#the-clock), [The sound](docs/movies.md#the-sound), [The picture](docs/movies.md#the-picture), [The memory](docs/movies.md#the-memory), [The file](docs/movies.md#the-file), [The decoder's files](docs/movies.md#the-decoders-files), [The Windows decoder](docs/movies.md#the-windows-decoder), [The Android decoder](docs/movies.md#the-android-decoder), [The buttons](docs/movies.md#the-buttons), [Lines on standard error](docs/movies.md#lines-on-standard-error), [Not done](docs/movies.md#not-done), [The tests](docs/movies.md#the-tests) |
| [Compressed blocks](docs/compressed_blocks.md) | the three calls, what the writer supports |
| [Network pages](docs/network_pages.md) | the allocator's arguments and its interface |
