// @flags /O2 /Gr
/* The static memory pool: one block of memory from which mainly the sound code cuts its record pools. */

#include "pool_storage.h"
#include "base_definitions.h"
#include "crc.h"
#include "data_array.h"
#include "globals.h"
#include "static_memory_pool.h"

// Sets the flag that says the static memory pool is initialized, when a new map begins.
// @retail 0x11cc10
void static_memory_pool_mark_initialized(void)
{
	g_game_state_block.flags.legacy.initialized_byte = true;
}

// Cuts a named pool of records from the static memory, on a 4-byte boundary, and adds its size to the
// checksum. It does not check that the block has room.
// @retail 0x11cc20
s_record_pool *record_pool_new_in_static_memory(long maximum_count, const char *name, long size)
{
	byte *top = (byte *)(g_game_state_block.size + g_game_state_block.base);
	byte *memory = (byte *)(((dword)top + 3) & ~3);
	long aligned_size = (memory - top) + sizeof(s_record_pool) + maximum_count * size + ((maximum_count + 31) >> 5) * 4;

	g_game_state_block.size += aligned_size;
	crc32_add_bytes(&g_game_state_block.checksum, &aligned_size, sizeof(aligned_size));
	record_pool_initialize_in_place((s_record_pool *)memory, name, maximum_count, size, 0, g_memory_noop_allocator);
	return (s_record_pool *)memory;
}

s_pool_storage g_game_state_block;
