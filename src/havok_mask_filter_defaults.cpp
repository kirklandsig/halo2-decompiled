// @flags /O2 /GL- /GX
// A new settings block enables every bit in the first group mask and clears the other 31 masks.
// The default constructor of the live filter enables all 32 masks.
#include <new>
#include "havok_growable_array.h"
#include "havok_mask_filter_defaults.h"
#include "havok_default_construction.h"
#include "havok_memory_copy.h"

enum
{
	k_collision_group_count = 32
};

#define k_all_collision_groups_mask 0xffffffff

static const unsigned long g_havok_default_collision_mask_table[k_collision_group_count] =
{
	k_all_collision_groups_mask
};

class c_havok_default_pair_settings
{
public:
	long field_0;
	unsigned char masks[sizeof(g_havok_default_collision_mask_table)];

	c_havok_default_pair_settings()
	{
		havok_noop_constructor(this);
		field_0 = 0;
		havok_memory_copy_bytes(masks, g_havok_default_collision_mask_table, sizeof(masks));
	}
};

// @retail 0x2fbad0
void __cdecl havok_mask_filter_init_settings(void *memory)
{
	new (memory) c_havok_default_pair_settings;
}
