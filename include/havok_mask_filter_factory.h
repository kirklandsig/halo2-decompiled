/* Create a collision group filter with a copy of the supplied setting and all 32 group masks. */

#ifndef HAVOK_MASK_FILTER_FACTORY_H
#define HAVOK_MASK_FILTER_FACTORY_H

class c_havok_collision_group_filter;
struct s_havok_mask_filter_description;

c_havok_collision_group_filter *__cdecl havok_mask_filter_create(
	s_havok_mask_filter_description const &settings);

#endif
