<!-- Caller contracts and test evidence for the native library code. -->
# Native library calls

The 32-bit host supplies movie failure handling, the compressed blocks used by the game, and the allocator over the network page heap. Each public entry uses the spelling and calling convention emitted by a game caller. The native definitions are C99.

## Movies

Opening a movie returns a null handle. The game releases its temporary reservation and returns before it reads the movie dimensions, configures a track or creates a texture. The activity query then returns false. The main intro uses that result to continue, attract mode restarts its idle timer, and the credits script returns to its caller. [Playback setup and update](../../src/unknown_01e930.cpp), [main intro](../../src/unknown_12be90.cpp), [attract mode](../../src/user_interface_attract_mode.cpp), [loading](../../src/loading.cpp), [menu dispatch](../../src/unknown_147f6d.cpp), [credits](../../src/unknown_29f5b0.cpp).

| Call | Game caller | Native behavior |
| --- | --- | --- |
| Install memory callbacks | Lifecycle initialization at 0x155ea0 | Take the allocation and release pointers and keep neither: no movie opens, so nothing is ever allocated through them. Return 0. The caller ignores the return value and marks playback initialized. |
| Select movie audio (0x3e0450) | Playback setup at 0x156090, when its sound device is present | Accept the supplied opener and device. Return void. |
| Open movie audio (0x3e3c90) | Address passed by setup at 0x156090 | Return null for a device. |
| Open movie (0x3e0af0) | Setup at 0x156090 passes a name and either 0 or 0x08002000 | Return null for either flag value. The failing open makes no memory callback. |
| Select track outputs (0x3e2630) | Setup at 0x156090 passes track zero, a bin array and a count of two or four | Return 0. The arrays belong to the caller. |
| Set track gains (0x3e2680) | The same setup passes the selected bins and a parallel gain array | Return 0 and leave the input arrays alone. |
| Frame wait (0x3e2330) | Update at 0x155f80 negates the result when polling and loops while it is nonzero when waiting | Return 0 immediately. |
| First frame step (0x3e2870) | Frame preparation at 0x1568d0 | Return 0. The caller ignores the result. |
| Second frame step (0x3e2e50) | The next call in frame preparation at 0x1568d0 | Return void. |
| Copy the frame (0x3e2830) | Frame preparation at 0x1568d0 passes locked pixels, pitch, height, offsets and flags | Return 0 and write zero bytes. |
| Close (0x3e2ff0) | Playback cleanup at 0x156560, its release callback at 0x1566c0, and lifecycle cleanup at 0x155f10 | Return void for any handle, including null. Each caller clears its own handle. |

The playback unit references all ten numeric calls. Lifecycle cleanup also calls close. Initialization declares the memory hook locally. [Movie calls](../../src/unknown_01e930.cpp), [lifecycle close](../../src/unknown_03d380.cpp), [shared close declaration](../../include/unknown_03d380.h), [registration](../../src/unknown_155ea0.cpp).

## Compressed blocks

| Call | Game caller | Native behavior |
| --- | --- | --- |
| Write the container (0x2cb510) | The writer at 0x1995a0 reserves four bytes for the original size and passes the remaining destination, capacity, source, byte count, level, two pool callbacks and their context | Write the RFC 1950 container. Return 0 and replace the capacity with the actual byte count on success. Return -5 for insufficient space, -4 for a failed allocation and -2 for invalid arguments. Commit the length only on success. |
| Read blocks (0x2ce9e0) | The game stream loop at 0x2cc9d0 passes its block state, stream and current result | Consume the RFC 1951 compressed format, advance both cursors and totals, and retain partial input fields, matches and window history across calls. Return 1 at the final block, 0 on progress, the supplied result when stalled, or -3 for invalid data. Invalid stream storage returns -2. The game handles the container header, trailer and dictionary request. |
| Update its checksum (0x2ce7b0) | Game stream setup at 0x2cc8d0 installs the callback for a wrapped stream. Block reset at 0x2ce8e0 calls it with a null buffer. The native reader calls it for emitted bytes | A null buffer yields 1. Otherwise resume the two sums from the supplied word. The low half holds the byte sum and the high half holds its running sum, both modulo 65521. A nonnull empty span preserves the seed. |

The upload writer supplies level 3. The simulation view supplies level 9. Both use a 32 KiB history and fixed Huffman codes for literals and matches. The writer examines up to 16 candidate matches at level 3 and 256 at level 9. It selects stored blocks when they take fewer bytes or tie. Level 0 always stores. The native writer also accepts levels 1 through 9 and selects level 6 for -1. Its paired callbacks receive the game context and one 196,608-byte workspace. An omitted pair uses host memory. The reader handles stored, fixed and dynamic blocks and uses the window and table space the game already allocated. [Upload writer](../../src/unknown_0b3d30.cpp), [simulation view](../../src/unknown_085540.cpp), [outer writer](../../src/unknown_199560.cpp), [outer reader](../../src/unknown_199740.cpp), [decoder setup and reset](../../src/unknown_2cb5b0.cpp), [game stream loop](../../src/unknown_2cc9d0.cpp), [RFC 1950 container](https://www.rfc-editor.org/rfc/rfc1950), [RFC 1951 compressed format](https://www.rfc-editor.org/rfc/rfc1951).

Fixed codes make the output larger than the original library's, which also writes dynamic ones (the usual library below is a host copy of the same kind). On made-up data at level 9 it was 1.12 to 1.35 times the usual library's size, and up to 6.5 times on zeros alone. The one caller with a limit is the simulation view, which packs the 0x3fe000-byte game state into 0x40000 bytes less four. Round 271 read the live state every 45 s through two loads of a split screen game: about 200,000 to 216,000 bytes of it were not zero, and it packed to 111,000 to 122,000 bytes here against 87,000 to 98,000 with the usual library, less than half of the room. That view type is not the one a system link game uses, so no run has reached the call itself. A state that the usual library packs to more than about 205,000 bytes would need dynamic codes here.

## Network pages

The holder placement-constructs the game page heap in its reservation. It then constructs a network allocator separately. Its derived constructor writes a virtual table pointer after the library constructor returns. The game object emits a weak one-slot table for that write, while the interface in the other units calls slots up to 13. The native object supplies a strong definition of the same derived table with the five used entries. This works through ordinary game construction. [Construction and table data](../../src/unknown_081780.cpp), [calling interface and holder destruction](../../include/globals.h), [page provider interface](../../include/unknown_1a1940.h).

The game constructs the library base at 0x32a850 with the following arguments in order. Only one configuration appears in the source. For the fixed arguments with no observed selection or subsequent read, the port accepts the supplied value without assigning it an inferred setting.

| Position | Value passed by the game | Rule used by the port |
| ---: | --- | --- |
| 1 | Small size table | Borrow the zero-terminated four-word rows. Select the first class large enough for the request. The first word sets slot size and the third gives the preferred span size. |
| 2 | Large size table | Borrow rows of the same shape. Search these for larger requests and when the small table has no fit. A request above the last row gets its own page run. The second and fourth words of either table have no separate effect on this allocation path. |
| 3 | 0x800 | Accepted as supplied. The game shows one value. |
| 4 | 0 | Accepted as supplied. |
| 5 | 0x400 | Use as the boundary for consulting the large table first. Its first row starts at this size. |
| 6 | 0x100000 | Accepted as supplied. The backing heap determines available capacity. |
| 7 | Pointer to the four values 1, 4, 16 and 64 | Borrowed input. The game's allocation requests always pass two zero options. Slots on that path use word alignment or better. |
| 8 | Placement-constructed page heap | Use its virtual page-size, allocation and release calls. The caller owns the heap and reservation. A null provider gives an empty allocator. |
| 9 | 1 | Accepted as supplied. |
| 10 | 0 | Accepted as supplied. |
| 11 | 4 | Accepted as supplied. The source passes four table values at position 7. |
| 12 | 0x400 | Accepted as supplied. |
| 13 | 0 | Accepted as supplied. |

| Interface call | Argument and result rules | Caller evidence |
| --- | --- | --- |
| Allocate, slot 5 | Take the requested signed byte count. The two trailing options are both zero in the game. Return a stable address inside the supplied heap, or null when it cannot fit. A zero-byte state takes a releasable minimum slot. A negative count fails. | The shared game helper compacts and retries once on failure, then counts a successful block. Entity state creation also treats a missing state block as failure. [Allocation helper](../../src/unknown_096e90.cpp), [entity state](../../src/unknown_08ad30.cpp), [stream fragments](../../src/network_streams.cpp). |
| Query, slot 1 | Match a live block start in this allocator. Return true and, when an output pointer is supplied, write one game word containing the requested size. On a miss return false and write -1 if asked. | Stream, simulation and session paths query before release. Several set their own fallback to -1 on a miss. [Stream cleanup](../../src/network_streams.cpp), [simulation cleanup](../../src/unknown_08b110.cpp), [session search](../../src/online_session_search.cpp). |
| Release, slot 0 | The caller passes the original pointer and -1. Reuse its recorded slot. Null, interior, foreign and already released addresses have no live slot to release. Return void. The caller maintains its block count. | [Shared release](../../include/unknown_096ed0.h), [session client](../../src/network_session_client.cpp), [entity cleanup](../../src/unknown_08ad30.cpp). |
| Compact, slot 10 | The argument is zero. Return wholly empty spans to the supplied heap, preserving the addresses of all live blocks. Return void. | [Allocation retry](../../src/unknown_096e90.cpp), [handle table retry](../../src/unknown_0984d0.cpp). |
| Dispose, slot 13 | Return every span and free its bookkeeping. Bit zero of the flags requests the game's scalar delete for the allocator object. The holder passes 1. Return void. | [Holder destructor](../../include/globals.h), [network teardown](../../src/unknown_081f80.cpp). |

The backing page interface also has two library calls. Its constructor at 0x329d20 returns the placement address. The game immediately fills the derived heap header and installs its own methods. The base destructor at 0x329e10 returns void. The derived heap owns its page bitmap in the reservation. Its allocation call receives a page-size-minus-one alignment mask, a page-rounded byte count and zero. Its release call receives the same start, byte count and zero. The game's bitmap updates the holder's page counter. The native allocator keeps individual block sizes outside the payload. [Construction](../../src/unknown_081780.cpp), [base declaration](../../include/unknown_1a1940.h), [page operations](../../src/unknown_1a1940.cpp).

## Physics start-up

The port loads the physics library's start-up values from the player's own executable. Set `HALO2_PORT_XBE` to select the file explicitly. Otherwise the loader opens `default.xbe` at the root of `HALO2_PORT_DRIVE_D`; the case of that name's letters does not matter, as in the runtime's names. Without the values the menus work and the game stops as the first level or match begins. So the loader keeps why it has none (no such file, one that does not open, or one it cannot read), `port_startup_values_missing()` answers it, and `port/link/data_folder.c` tells the player at the start, in a message window where nobody reads a terminal. It reads the section table at process start and applies the update after all file reads succeed. [Public executable format](https://xboxdevwiki.net/Xbe#Sections)

## Tests

Run `port/library/test.py` with Python 3. It uses the port's clang game command for the fixtures, C99 for the host objects, and a 32-bit native link. Its default inputs come from `port/`. The `--port-base` option selects another port snapshot. Build products and the per-check log go under `build/port/library/`.

The tests compare native definitions with names emitted by the game objects. They exercise the real movie registration and cleanup, the game's pool callbacks and decoder at both levels, and its real derived allocator and page bitmap. Hand-built containers also test the reader independently of the writer. They cover dynamic trees, a match across the full history window, short buffers, malformed data and exact checksum values. The allocator fixture constructs the private holder in its declaring translation unit and calls the public interface from a second game object, as the game does.

The start-up fixtures generate their own executable sections. Setting `HALO2_PORT_XBE` also enables a pass-or-fail test with the player's own executable. No other setting of the caller's reaches a fixture, so a test cannot write in a player's folders.
