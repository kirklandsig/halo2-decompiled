/* The world rebuilds collision pairs and rechecks volume overlaps after a change of filter.
   An island is a group of bodies simulated together. The rebuild visits both active islands
   and sleeping islands. Fixed bodies skip it.
   Each query volume tracks the bodies overlapping a box or shape. */

#ifndef HAVOK_WORLD_REFRESH_PAIRS_H
#define HAVOK_WORLD_REFRESH_PAIRS_H

#include "havok_growable_array.h"

struct s_havok_refiltered_island;
class c_havok_overlap_query_volume;

HAVOK_GROWABLE_ARRAY(s_havok_refiltered_islands, s_havok_refiltered_island *);

/* The world's list of query volumes. */
struct s_havok_refiltered_volumes
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(c_havok_overlap_query_volume *)

	inline c_havok_overlap_query_volume *&operator[](int index)
	{
		return data[index];
	}
};

/* The physics world, c_havok_world in havok_world.h, as the refresh sees it. query_volumes is its list
   called volumes. */
class c_havok_world_pair_refresher
{
public:
	char unknown0[8];
	s_havok_refiltered_islands active_islands;
	s_havok_refiltered_islands inactive_islands;
	char unknown20[0x120 - 0x20];
	s_havok_refiltered_volumes query_volumes;

	/* Rebuilds the collision pairs of all movable bodies and rechecks every query volume against the filter. */
	void havok_world_refresh_collision_pairs();
};

#endif
