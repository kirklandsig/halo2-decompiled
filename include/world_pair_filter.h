#ifndef WORLD_PAIR_FILTER_H
#define WORLD_PAIR_FILTER_H

#include "reference_base_318970.h"

struct s_havok_pair_filter_result;
struct s_havok_pair_filter_collidable;

// The world owns a reference to this two-slot pair filter at +0x250.
class c_havok_world_pair_filter : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(4)
	virtual s_havok_pair_filter_result query_pair(s_havok_pair_filter_collidable const *a, s_havok_pair_filter_collidable const *b) const;
};

typedef char assert_world_pair_filter_size[(sizeof(c_havok_world_pair_filter) == 8) ? 1 : -1];

#endif
