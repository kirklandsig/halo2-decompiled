// @flags /O2 /GL- /GX
// The physics library builds a collision group filter from the supplied table of enabled pairs.
#include "pair_filter_class.h"
#include "physlib_mask_filter_factory.h"

// @retail 0x2fba40
c_physlib_collision_group_filter *__cdecl physlib_mask_filter_create(s_physlib_mask_filter_settings const &settings)
{
	return new c_physlib_collision_group_filter(settings);
}
