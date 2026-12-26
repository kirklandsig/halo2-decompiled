/* The physics world checks pairs of bodies for fixed or keyframed motion. */

#ifndef WORLD_PAIR_FILTER_H
#define WORLD_PAIR_FILTER_H

#include "havok_reference_base.h"
#include "layout_checks.h"

enum { k_havok_pair_filter_memory_class = 4 };

struct s_havok_pair_filter_result;
struct s_havok_pair_filter_collidable;

/* Each world keeps a reference to this filter in pair_filter. */
class c_havok_world_pair_filter : public c_havok_reference_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_pair_filter_memory_class)

	/* Returns 1 if either owner is fixed or keyframed, even if the keyframed body is moving. */
	virtual s_havok_pair_filter_result query_pair(
		s_havok_pair_filter_collidable const *first, s_havok_pair_filter_collidable const *second) const;
};

CHECK_SIZE(c_havok_world_pair_filter, 8);

#endif
