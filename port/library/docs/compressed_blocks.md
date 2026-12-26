# Compressed blocks

| Call | Game caller | Native behavior |
| --- | --- | --- |
| Write the container (0x2cb510) | The writer at 0x1995a0 reserves four bytes for the original size and passes the remaining destination, capacity, source, byte count, level, two pool callbacks and their context | Write the RFC 1950 container. Return 0 and replace the capacity with the actual byte count on success. Return -5 for insufficient space, -4 for a failed allocation and -2 for invalid arguments. Commit the length only on success. |
| Read blocks (0x2ce9e0) | The game stream loop at 0x2cc9d0 passes its block state, stream and current result | Consume the RFC 1951 compressed format, advance both cursors and totals, and retain partial input fields, matches and window history across calls. Return 1 at the final block, 0 on progress, the supplied result when stalled, or -3 for invalid data. Invalid stream storage returns -2. The game handles the container header, trailer and dictionary request. |
| Update its checksum (0x2ce7b0) | Game stream setup at 0x2cc8d0 installs the callback for a wrapped stream. Block reset at 0x2ce8e0 calls it with a null buffer. The native reader calls it for emitted bytes | A null buffer yields 1. Otherwise resume the two sums from the supplied word. The low half holds the byte sum and the high half holds its running sum, both modulo 65521. A nonnull empty span preserves the seed. |

The upload writer supplies level 3. The simulation view supplies level 9. Both use a 32 KiB history and fixed Huffman
codes for literals and matches. The writer examines up to 16 candidate matches at level 3 and 256 at level 9. It selects
stored blocks when they take fewer bytes or tie. Level 0 always stores. The native writer also accepts levels 1 through
9 and selects level 6 for -1. Its paired callbacks receive the game context and one 196,608-byte workspace. An omitted
pair uses host memory. The reader handles stored, fixed and dynamic blocks and uses the window and table space the game
already allocated. [Upload writer](../../../src/online_storage.cpp), [simulation
view](../../../src/simulation_remote_machine_view.cpp), [outer writer](../../../src/zlib_block_compress.cpp), [outer
reader](../../../src/zlib_block_decompress.cpp), [decoder setup and reset](../../../src/zlib_inflate_streams.cpp), [game
stream loop](../../../src/zlib_inflate_loop.cpp), [RFC 1950 container](https://www.rfc-editor.org/rfc/rfc1950), [RFC
1951 compressed format](https://www.rfc-editor.org/rfc/rfc1951).

**Fixed codes make the output larger** than the original library's, which also writes dynamic ones: on made-up data at
level 9 1.12
to 1.35 times the usual library's size, and up to 6.5 times on zeros alone. The one caller with a limit is the
simulation view,
which packs the 0x3fe000-byte game state into 0x40000 bytes less four. A split screen game's live state packed to
111,000 to
122,000 bytes, less than half of the room. That view is not the one a system link game uses, so no run has reached the
call itself.
A state that the usual library packs to more than about 205,000 bytes would need dynamic codes here.
