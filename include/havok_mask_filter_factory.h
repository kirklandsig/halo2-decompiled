/* Create a collision group filter with a copy of the supplied leading word and all 32 group masks. */

#ifndef HAVOK_MASK_FILTER_FACTORY_H
#define HAVOK_MASK_FILTER_FACTORY_H

class c_havok_collision_group_filter;
struct s_havok_mask_filter_settings;

c_havok_collision_group_filter *__cdecl havok_mask_filter_create(
	s_havok_mask_filter_settings const &settings);

#endif
