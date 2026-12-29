/* The world rebuilds collision pairs and rechecks volume overlaps after a change of filter.
   An island is a group of bodies simulated together. The rebuild visits both active islands
   and sleeping islands. Fixed bodies skip it.
   Each query volume tracks the bodies overlapping a box or shape. */

#ifndef PHYSLIB_WORLD_REFRESH_PAIRS_H
#define PHYSLIB_WORLD_REFRESH_PAIRS_H

#include "physlib_growable_array.h"

struct s_physlib_refiltered_island;
class c_physlib_overlap_query_volume;

PHYSLIB_GROWABLE_ARRAY(s_physlib_refiltered_islands, s_physlib_refiltered_island *);

/* The world's list of query volumes. */
struct s_physlib_refiltered_volumes
{
	PHYSLIB_GROWABLE_ARRAY_MEMBERS(c_physlib_overlap_query_volume *)

	inline c_physlib_overlap_query_volume *&operator[](int index)
	{
		return data[index];
	}
};

/* The physics world, c_physlib_world in physlib_world.h, as the refresh sees it. query_volumes is its list
   called volumes. */
class c_physlib_world_pair_refresher
{
public:
	char unknown0[8];
	s_physlib_refiltered_islands active_islands;
	s_physlib_refiltered_islands inactive_islands;
	char unknown20[0x120 - 0x20];
	s_physlib_refiltered_volumes query_volumes;

	/* Rebuilds collision pairs as it visits active and then sleeping islands. A sleeping island that wakes
	   during the second pass can miss its turn. The world rechecks every query volume against the filter. */
	void physlib_world_refresh_collision_pairs();
};

#endif
