// @flags /O2 /GL-
// The name table starts with 16 empty slots. Its 128 bytes hold both keys and values.

#include "reference_name_registry.h"
#include "havok_memory_fill.h"

enum
{
	k_havok_name_table_initial_capacity = 16,
	k_havok_name_table_initial_mask = k_havok_name_table_initial_capacity - 1,
	k_havok_name_table_initial_bytes = k_havok_name_table_initial_capacity * 2 * (long)sizeof(unsigned long),
	_havok_allocation_tag_array = 0x12
};

// @retail 0x2d9470
s_havok_name_table::s_havok_name_table()
{
	slots = (unsigned long *)g_havok_block_allocator->allocate_block(k_havok_name_table_initial_bytes, _havok_allocation_tag_array);
	havok_memory_fill_bytes(slots, 0, k_havok_name_table_initial_bytes);
	entry_count = 0;
	mask = k_havok_name_table_initial_mask;
}
