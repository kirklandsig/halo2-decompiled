/* The physics world uses this filter to select pairs of bodies for a search for the time
   of first contact, the moment within a step at which the two bodies meet. */

#ifndef WORLD_PAIR_FILTER_H
#define WORLD_PAIR_FILTER_H

#include "physlib_reference_base.h"
#include "layout_checks.h"

enum { k_physlib_pair_filter_memory_class = 4 };

/* The answer of a filter for one pair: 1 if the pair needs the search, otherwise 0. */
struct s_physlib_pair_filter_result
{
	unsigned char value;
	s_physlib_pair_filter_result(unsigned char answer) : value(answer) {}
};
CHECK_SIZE(s_physlib_pair_filter_result, 1);

struct s_physlib_pair_filter_collidable;

/* The test behind c_physlib_world_pair_filter::query_pair, in physlib_pair_motion_filter.cpp. */
class c_physlib_pair_motion_filter
{
public:
	/* Selects the pair if either body is fixed or keyframed. A keyframed body can move, but it follows a given path. */
	s_physlib_pair_filter_result physlib_pair_has_fixed_or_keyframed_body(
		s_physlib_pair_filter_collidable const *first_collidable,
		s_physlib_pair_filter_collidable const *second_collidable) const;
};

/* Each world starts with this filter in pair_filter. The game can replace it with the component
   listener's pair_filter. */
class c_physlib_world_pair_filter : public c_physlib_reference_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_pair_filter_memory_class)

	/* Selects the pair if the body of either collidable is fixed or keyframed, even if it moves. */
	virtual s_physlib_pair_filter_result query_pair(
		s_physlib_pair_filter_collidable const *first, s_physlib_pair_filter_collidable const *second) const;
};

CHECK_SIZE(c_physlib_world_pair_filter, 8);

#endif
