// @flags /O2 /GL-
// The name table starts with 16 empty slots. Its 128 bytes hold both keys and values.

#include "reference_name_registry.h"
#include "physlib_memory_fill.h"

enum
{
	k_physlib_name_table_initial_capacity = 16,
	k_physlib_name_table_initial_mask = k_physlib_name_table_initial_capacity - 1,
	k_physlib_name_table_initial_bytes = k_physlib_name_table_initial_capacity * 2 * (long)sizeof(unsigned long)
};

// @retail 0x2d9470
s_physlib_name_table::s_physlib_name_table()
{
	slots = (unsigned long *)g_physlib_block_allocator->allocate_block(k_physlib_name_table_initial_bytes, k_physlib_array_block_tag);
	physlib_memory_fill_bytes(slots, 0, k_physlib_name_table_initial_bytes);
	entry_count = 0;
	mask = k_physlib_name_table_initial_mask;
}
