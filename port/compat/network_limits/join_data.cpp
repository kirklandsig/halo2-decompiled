// Tests that a machine joining a running game accepts only the right size of game state from the host.
// The packed data starts with the size it expands to. The test also checks that the decoder rejects
// a block that ends early.
// @with port/library/blocks.c port/library/checksum.c

#include "../../../src/network/simulation/simulation_world_and_updates.cpp"
#include "../../../src/base/zlib_block_decompress.cpp"
#include "../../../src/base/zlib_block_compress.cpp"
#include "../../../src/base/zlib_inflate_streams.cpp"
#include "../../../src/base/zlib_inflate_loop.cpp"
#include "limits.h"

s_game_state_globals g_game_state_globals;            /* where the game's state is, among others */
static bool unloads_the_map;
void main_request_map_unload() { unloads_the_map = true; }
void game_state_modules_call_before_load(dword) {}
void game_state_modules_call_after_load(dword) {}
void texture_cache_take_back_block(long) {}

/* The unpacking works in a block of the texture cache. */
static s_page_cache_allocator texture_cache;
s_page_cache_allocator *g_texture_cache_physical_memory = &texture_cache;
long __stdcall texture_cache_borrow_memory(long size, long, long, long)
{
	return (long)memory_before_a_wall(size);
}
/* Stand in for the clock by which the game limits its wait for that block. The first try succeeds here, so the time does
   not matter. On x86 the game calls port_time_stamp_in_place, on ARM port_time_stamp. */
extern "C" void __cdecl port_time_stamp_in_place(void) {}
extern "C" unsigned __int64 __cdecl port_time_stamp(void) PORT_C_LABEL("port_time_stamp");
extern "C" unsigned __int64 __cdecl port_time_stamp(void) { return 0; }

/* The game gives the decoder working memory from a pool in the texture cache.
   Here each allocation ends at a protected page instead. */
void loop_allocator_initialize(s_loop_allocator *, long, const char *, c_memory_source *) {}
void *__stdcall loop_allocator_zalloc(void *, long count, long size) { return memory_before_a_wall(count * size); }
void __stdcall loop_allocator_zfree(void *, void *) {}

static unsigned char *packed;
static long packed_bits;

/* Appends the low count bits of value to the packed data, lowest bit first. */
static void pack_bits(unsigned long value, long count)
{
	for (long i = 0; i < count; i++, packed_bits++)
		packed[packed_bits / 8] |= (value >> i & 1) << packed_bits % 8;
}

/* Writes a code from the compression format's fixed table. These codes go into the block
   high bit first. Ordinary fields go in low bit first. */
static void pack_code(unsigned long code, long count)
{
	while (count--)
		pack_bits(code >> count & 1, 1);
}

/* Writes the four bytes of a size or checksum, most significant byte first. */
static void pack_big_endian_32(unsigned long value)
{
	for (long i = 3; i >= 0; i--)
		pack_bits(value >> (8 * i), 8);
}

/* Builds a block of packed zeros and returns its packed size in bytes.
   The block starts with a header that holds size, the number of bytes it unpacks to.
   It gives 1 to 258 zeros directly, then repeats the last zero in groups of 258. */
static long pack_zeros(long size)
{
	enum { REPEAT_LENGTH = 258 };

	memset(packed, 0, k_join_buffer_size);
	packed_bits = 0;
	pack_big_endian_32(size);
	pack_bits(0x0178, 16);              /* the header of the format */
	pack_bits(1 | 1 << 1, 3);           /* the last block, with the codes that are fixed */
	long left = size;
	for (long literals = 1 + (size - 1) % REPEAT_LENGTH; literals; literals--, left--)
		pack_code(0x30, 8);             /* the fixed code for one zero byte */
	for (; left; left -= REPEAT_LENGTH)
	{
		pack_code(0xc5, 8);             /* a length of 258 */
		pack_code(0, 5);                /* a distance of 1 */
	}
	pack_code(0, 7);                    /* the end */
	packed_bits = (packed_bits + 7) / 8 * 8;
	/* For zero bytes the low Adler-32 sum stays at 1. The high sum adds that 1 for each byte. */
	enum { ADLER32_MODULUS = 65521 };
	pack_big_endian_32(((unsigned long)(size % ADLER32_MODULUS) << 16) | 1);
	return packed_bits / 8;
}

/* Returns true if the decoder accepts a packed block with its last 100 bytes missing.
   The remaining data ends at the last byte the decoder may read. */
static bool unpacks_without_its_end(void)
{
	long size = pack_zeros(k_game_state_size) - 100, unpacked;
	unsigned char *part = memory_before_a_wall(size);

	memcpy(part, packed, size);
	return zlib_block_decompress(part, size, g_game_state_globals.base_address, &unpacked);
}

/* Returns true if the joining machine accepts a game state that unpacks to this many bytes. */
static bool joins_with(long size)
{
	static c_simulation_world_state world;

	unloads_the_map = false;
	world.role = _world_synchronous_client;
	world.connection_state = _world_connection_joining;
	world.buffer = packed;
	world.buffer_size = pack_zeros(size);
	return world_buffer_complete(&world, world.buffer_size);
}

static void port_test(void)
{
	/* The game asks the cache for a block only if it has pages. */
	texture_cache.page_count = 1;
	packed = memory_before_a_wall(k_join_buffer_size);
	g_game_state_globals.base_address = memory_before_a_wall(k_game_state_size);
	limit_check(joins_with(k_game_state_size) && !unloads_the_map, "a state of the right size is taken");
	limit_check(!unpacks_without_its_end(), "data that breaks off is refused");
	limit_check(!joins_with(k_game_state_size - 1) && unloads_the_map, "one that is too small ends the join");
	limit_check(!joins_with(k_game_state_size + 1) && unloads_the_map, "one that is a byte too large ends the join");
	limit_check(!joins_with(k_game_state_size + 0x100000) && unloads_the_map, "one that is far too large ends the join");
}
