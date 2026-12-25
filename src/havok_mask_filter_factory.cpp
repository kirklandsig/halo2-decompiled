// @flags /O2 /GL- /GX
// Havok builds a collision group filter from the supplied table of enabled pairs.
#include "pair_filter_class.h"
#include "havok_mask_filter_factory.h"

// @retail 0x2fba40
c_havok_collision_group_filter *__cdecl havok_mask_filter_create(s_havok_mask_filter_description const &settings)
{
	return new c_havok_collision_group_filter(settings);
}
