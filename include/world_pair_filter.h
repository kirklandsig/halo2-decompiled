// The filter that a physics world asks about a pair of bodies.

#ifndef WORLD_PAIR_FILTER_H
#define WORLD_PAIR_FILTER_H

#include "havok_reference_base.h"

struct s_havok_pair_filter_result;
struct s_havok_pair_filter_collidable;

// Tests whether either body is stationary or keyframed. The world holds a reference to it in pair_filter.
class c_havok_world_pair_filter : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(4)
	virtual s_havok_pair_filter_result query_pair(s_havok_pair_filter_collidable const *a, s_havok_pair_filter_collidable const *b) const;
};

typedef char assert_world_pair_filter_size[(sizeof(c_havok_world_pair_filter) == 8) ? 1 : -1];

#endif
