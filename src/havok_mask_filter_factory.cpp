// @flags /O2 /GL- /GX
// Havok collision-filter descriptor creator (retail descriptor at g_havok_mask_filter_callback_table).
#include "pair_filter_class.h"

// Creates a collision filter from the supplied table of enabled pairs.
// @retail 0x2fba40
c_havok_collision_group_filter *__cdecl havok_mask_filter_create(s_havok_mask_filter_description const &settings)
{
	return new c_havok_collision_group_filter(settings);
}
