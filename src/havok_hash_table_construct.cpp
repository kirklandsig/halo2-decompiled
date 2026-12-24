// @flags /O2 /GL-
// The name table starts with 16 empty slots. Its 128 bytes hold both keys and values.

#include "reference_name_registry.h"

void __cdecl havok_memory_fill_bytes(void *buffer, int value, unsigned long size);

// @retail 0x2d9470
s_havok_name_table::s_havok_name_table()
{
	slots = (unsigned long *)g_havok_block_allocator->allocate_block(0x80, 0x12);
	havok_memory_fill_bytes(slots, 0, 0x80);
	entry_count = 0;
	mask = 0xf;
}
