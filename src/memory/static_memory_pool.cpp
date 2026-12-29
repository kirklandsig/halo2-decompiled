// @flags /O2 /Gr
/* The static memory pool: one block of memory from which mainly the sound code cuts its record pools. */

#include "static_memory_pool_state.h"
#include "crc.h"
#include "data_array.h"
#include "globals.h"
#include "static_memory_pool.h"

enum
{
	k_pool_alignment_mask = sizeof(dword) - 1,
	k_bitmap_word_shift = 5,
	k_bitmap_word_round_up = (1 << k_bitmap_word_shift) - 1
};

// Sets the flag that says the static memory pool is initialized, when a new map begins. Nothing reads the flag.
// The pool is ready before that, because program_initialize reserves its block at startup.
// @retail 0x11cc10
void static_memory_pool_mark_initialized(void)
{
	g_static_memory_pool.flags.bytes.initialized_byte = true;
}

// Cuts a named pool of records from the static memory, on a 4-byte boundary, adds its size to the
// checksum and returns it. It does not check that the block has room. The caller must activate the
// pool (set valid and clear its records with record_pool_release_all) before allocating records.
// @retail 0x11cc20
s_record_pool *record_pool_new_in_static_memory(long maximum_count, const char *name, long record_size)
{
	byte *unaligned_start = (byte *)(g_static_memory_pool.size + g_static_memory_pool.base);
	byte *pool_start = (byte *)(((dword)unaligned_start + k_pool_alignment_mask) & ~k_pool_alignment_mask);
	// Charge the leading alignment padding to this allocation. The bitmap follows the records in whole
	// words. Each record has one bit, set while the record is in use.
	long allocation_size = (pool_start - unaligned_start) + sizeof(s_record_pool) + maximum_count * record_size +
		((maximum_count + k_bitmap_word_round_up) >> k_bitmap_word_shift) * (long)sizeof(dword);

	g_static_memory_pool.size += allocation_size;
	crc32_add_bytes(&g_static_memory_pool.checksum, &allocation_size, sizeof(allocation_size));
	record_pool_initialize_in_place((s_record_pool *)pool_start, name, maximum_count, record_size, 0, g_memory_noop_allocator);
	return (s_record_pool *)pool_start;
}

s_static_memory_pool g_static_memory_pool;
