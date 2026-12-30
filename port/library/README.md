# Native library calls

The library calls of the game that no other folder answers: its films, the compressed blocks, the allocator over the
network's page heap, and the start-up values of the physics. Each function has the very name and calling convention by
which the game calls it. The files are C99.

## The files

| Files | What they do |
| --- | --- |
| `movie.c`, `film_file.h`, `movie_decoder.h`, `film_report.h` | the film player; the reader of a film's file; the decoder, loaded by name as the game runs; what the log and the app's report say of a film |
| `blocks.c`, `checksum.c`, `encode.c`, `format.h` | the reader of compressed blocks, their checksum, the writer, and what they share |
| `pages.c` | the allocator over the network's page heap |
| `startup.c` | the physics' start-up values |
| `film_decoder_build.sh` | builds the films' decoder for Windows, Linux and Android from FFmpeg's release archive |
| `test.py`, `movie_test.py`, `startup_test.py`, `movie_*_test.*`, `*_test.cpp`, `pages_test_factory.cpp`, `checks.h` | the tests |
| `film_decoder_build_test.py` | tests what `film_decoder_build.sh` reports when `make` fails. `test.py` does not run it |
| `film_test_decoder.c` | stands in for the decoder where the tests of the app's library play a film |

## Physics start-up

The physics library's start-up values are in no source file. As the program starts, `startup.c` reads them from the
player's own executable: the file that `HALO2_PORT_XBE` names, else `default.xbe` in the folder or on the disc image that
`HALO2_PORT_DRIVE_D` names, in capitals or small letters. It finds them by the file's section table ([the public
format](https://xboxdevwiki.net/Xbe#Sections)) and sets them only when all of them were read.

Without the values the menus work, and the game stops as the first level or match begins. So
`port_startup_values_missing()` says why there are none (no such file, one that does not open, or one that cannot be
read), and `port/link/data_folder.c` tells the player at the start, in a message window where nobody reads a terminal.

## Tests

    python3 port/library/test.py

It needs clang and a 32-bit C library, and no game data. It links files of the game with this folder's and calls them as
the game does. Programs and the log of each check go to `build/port/library/`; `--port-base DIR` takes `probe.py`,
`compat/`, `platform/` and `runtime/` from another copy of `port/`. The files of this folder still come from this copy.

- **Names:** each function here has the name that the game's compiled files ask for.
- **Films:** the game's own code registers and closes the film player.
- **Compressed blocks:** the game's own code reads them, at both of its levels. The reader is also tried on blocks that
  the writer did not make: other code tables, a repeat from the farthest place allowed, short buffers, damaged data,
  exact checksums.
- **Network pages:** the game's own allocator and its list of pages, called from a second file as the game does.

[The film tests](docs/movies.md#the-tests) write their own films and keep their own time. The start-up tests make their
own small executables; with `HALO2_PORT_XBE` set, one more test reads yours and says only whether that worked. With
`HALO2_PORT_DRIVE_D` naming a folder that has the game's films, the film tests play those too. No other setting of yours
reaches a test, so none can write in a player's folders.
`port/link/library_windows_test.py` runs the same tests as Windows programs, but for those that play films.

## Where the rest is

| Page | What it has |
| --- | --- |
| [Movies](docs/movies.md) | the game's eleven film calls; [The record](docs/movies.md#the-record), [The clock](docs/movies.md#the-clock), [The sound](docs/movies.md#the-sound), [The picture](docs/movies.md#the-picture), [The memory](docs/movies.md#the-memory), [The file](docs/movies.md#the-file), [The decoder's files](docs/movies.md#the-decoders-files), [The Windows decoder](docs/movies.md#the-windows-decoder), [The Android decoder](docs/movies.md#the-android-decoder), [The buttons](docs/movies.md#the-buttons), [Lines on standard error](docs/movies.md#lines-on-standard-error), [Lines in the app's report](docs/movies.md#lines-in-the-apps-report), [Not done](docs/movies.md#not-done), [The tests](docs/movies.md#the-tests) |
| [Compressed blocks](docs/compressed_blocks.md) | the three calls, what the writer supports |
| [Network pages](docs/network_pages.md) | the allocator's arguments and its interface |
