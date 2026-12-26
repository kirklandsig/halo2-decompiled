/* The physics world uses this filter to select pairs of bodies for a search for the time
   of first contact. */

#ifndef WORLD_PAIR_FILTER_H
#define WORLD_PAIR_FILTER_H

#include "havok_reference_base.h"
#include "layout_checks.h"

enum { k_havok_pair_filter_memory_class = 4 };

struct s_havok_pair_filter_result
{
	unsigned char value;
	s_havok_pair_filter_result(unsigned char v) : value(v) {}
};
CHECK_SIZE(s_havok_pair_filter_result, 1);

struct s_havok_pair_filter_collidable;

class c_havok_pair_motion_filter
{
public:
	s_havok_pair_filter_result havok_pair_has_immovable_body(
		s_havok_pair_filter_collidable const *a, s_havok_pair_filter_collidable const *b) const;
};

/* Each world starts with this filter in pair_filter. The game can replace it with the component listener. */
class c_havok_world_pair_filter : public c_havok_reference_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_pair_filter_memory_class)

	/* The result's value is 1 if either owner is fixed or keyframed, even if moving, and 0 otherwise. */
	virtual s_havok_pair_filter_result query_pair(
		s_havok_pair_filter_collidable const *first, s_havok_pair_filter_collidable const *second) const;
};

CHECK_SIZE(c_havok_world_pair_filter, 8);

#endif
