/* Havok builds a collision group filter from the supplied table of enabled pairs. */

#ifndef HAVOK_MASK_FILTER_FACTORY_H
#define HAVOK_MASK_FILTER_FACTORY_H

class c_havok_collision_group_filter;
struct s_havok_mask_filter_description;

c_havok_collision_group_filter *__cdecl havok_mask_filter_create(
	s_havok_mask_filter_description const &settings);

#endif
