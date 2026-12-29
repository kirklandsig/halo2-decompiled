/* Create a collision group filter with a copy of the supplied leading word and all 32 group masks. */

#ifndef PHYSLIB_MASK_FILTER_FACTORY_H
#define PHYSLIB_MASK_FILTER_FACTORY_H

class c_physlib_collision_group_filter;
struct s_physlib_mask_filter_settings;

c_physlib_collision_group_filter *__cdecl physlib_mask_filter_create(
	s_physlib_mask_filter_settings const &settings);

#endif
