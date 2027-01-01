# Compressed blocks

The game packs uploads and the state sent to a joining machine as a four-byte
unpacked size, high byte first, followed by a zlib stream. The game writes and
reads the size. The port's [writer](../encode.c) writes the whole zlib stream.
On reading, the game checks the stream header and trailer. The port supplies
the [deflate block reader](../blocks.c) and the [Adler-32 checksum](../checksum.c).

The addresses below are those of the console program. [format.h](../format.h)
defines the return values. Both the game and the port define `zlib_pack_buffer`.
[Which definition the link keeps](../../link/docs/names.md) explains why the
port's writer runs.

| Call | Game caller | Native behavior |
| --- | --- | --- |
| Write the container (0x2cb510) | The writer at 0x1995a0 reserves four bytes for the original size and passes the remaining destination, capacity, source, byte count, level, two pool callbacks and their context | Write the RFC 1950 container. Return 0 and replace the capacity with the actual byte count on success. Return -5 for insufficient space, -4 for a failed allocation and -2 for invalid arguments. Commit the length only on success. |
| Read blocks (0x2ce9e0) | The game stream loop at 0x2cc9d0 passes its block state, stream and current result | Consume the RFC 1951 compressed format, advance both cursors and totals, and retain partial input fields, matches and window history across calls. Return 1 at the final block, 0 on progress, the supplied result when stalled, or -3 for invalid data. Invalid stream storage returns -2. The game handles the container header, trailer and dictionary request. |
| Update its checksum (0x2ce7b0) | Game stream setup at 0x2cc8d0 installs the callback for a wrapped stream. Block reset at 0x2ce8e0 calls it with a null buffer. The native reader calls it for emitted bytes | A null buffer yields 1. Otherwise resume the two sums from the supplied word. The low half holds the byte sum and the high half holds its running sum, both modulo 65521. A nonnull empty span preserves the seed. |

The upload writer asks for level 3 and the simulation view for level 9. The writer accepts levels 0 to 9.
`-1` selects level 6. Level 0 stores the bytes unchanged. At other levels the writer tries fixed Huffman codes
with a 32 KiB history. It examines up to 16 candidate matches at level 3 and 256 at level 9. It uses stored
blocks if they are as small or smaller.

The search needs one 196,608-byte workspace. For levels 1 to 9 the writer calls the supplied allocation and release
functions with the game's context, or uses host memory if both are absent. Supplying only one is an error.
The reader handles stored, fixed and dynamic blocks and uses the window and table space the game
already allocated. [Upload writer](../../../src/network/online/online_storage.cpp), [simulation
view](../../../src/network/simulation/simulation_remote_machine_view.cpp), [outer writer](../../../src/base/zlib_block_compress.cpp), [outer
reader](../../../src/base/zlib_block_decompress.cpp), [decoder setup and reset](../../../src/base/zlib_inflate_streams.cpp), [game
stream loop](../../../src/base/zlib_inflate_loop.cpp), [RFC 1950 container](https://www.rfc-editor.org/rfc/rfc1950), [RFC
1951 compressed format](https://www.rfc-editor.org/rfc/rfc1951).

**Space limits.** The writer cannot make dynamic Huffman blocks, so a stream that fits with dynamic codes
may be too large here. Both callers have limits. The upload leaves room for its own header in a buffer of
0x400 or 0xa000 bytes. The simulation view gives the writer 0x40000 bytes for the 0x3fe000-byte game state.
In both cases the four-byte size comes out of the space available. If the stream does not fit,
`zlib_pack_buffer` returns -5 and `zlib_block_compress` returns false.
