// @flags /O2 /Gr
#include "pool_storage.h"
/* STATIC_MEMORY_POOL.CPP: a lifecycle callback (entry 2, field_c_5) */

#include "base_definitions.h"
#include "crc.h"
#include "data_array.h"
#include "globals.h"


/* the static memory pool (defined with the sound code, sound_driver_voices_and_fades.cpp) */

// Sets the flag that says the static memory pool is initialized, when a new map begins.
// @retail 0x11cc10
void static_memory_pool_mark_initialized(void)
{
	g_pool_storage.flags.legacy.initialized_byte = true;
}

// Cuts a named pool of records from the static memory and adds its size to the checksum.
// @retail 0x11cc20
s_record_pool *record_pool_new_in_static_memory(long maximum_count, const char *name, long size)
{
	byte *top = (byte *)(g_pool_storage.size + g_pool_storage.base);
	byte *memory = (byte *)(((dword)top + 3) & ~3);
	long aligned_size = (memory - top) + sizeof(s_record_pool) + maximum_count * size + ((maximum_count + 31) >> 5) * 4;

	g_pool_storage.size += aligned_size;
	crc32_add_bytes(&g_pool_storage.checksum, &aligned_size, sizeof(aligned_size));
	record_pool_initialize_in_place((s_record_pool *)memory, name, maximum_count, size, 0, g_46875c);
	return (s_record_pool *)memory;
}

s_pool_storage g_pool_storage;
