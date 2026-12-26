/* When a fixed body enters or leaves the world, the pair recorder skips other fixed bodies.
   It queues each remaining pair change on the other body's island and lists each affected island once. */

#ifndef HAVOK_PAIR_RECORDER_H
#define HAVOK_PAIR_RECORDER_H

#include "havok_growable_array.h"

/* Both additions and removals use links embedded in the two collidables. */
struct s_havok_broadphase_collision_pair
{
	struct s_havok_broadphase_pair_link *first;
	struct s_havok_broadphase_pair_link *second;
};

HAVOK_GROWABLE_ARRAY(s_havok_removed_pair_array, s_havok_broadphase_collision_pair);

/* Append a copy of the pair to the island's pending removals. */
class c_havok_island_pair_removals
{
public:
	char unknown0[0x8c];
	s_havok_removed_pair_array pairs;

	void havok_island_queue_pair_removal(s_havok_broadphase_collision_pair const *pair);
};

HAVOK_GROWABLE_ARRAY(island_pair_additions, s_havok_broadphase_collision_pair);

/* View of the island's pending additions used when a fixed body enters the world. */
struct s_havok_island_pair_queue
{
	char unknown0[0x80];
	island_pair_additions pairs;
};

/* The recorder skips fixed owners and queues other changes on the owner's island. */
struct s_havok_pair_owner_entity
{
	char unknown0[0x40];
	bool fixed;
	char unknown41[3];
	s_havok_island_pair_queue *group;
};

/* A pair points here, inside its collidable. The recorder uses only the address. */
struct s_havok_broadphase_pair_link
{
	long sweep_box_index;
};

/* The pair filter steps back by this header to reach the collidable from its endpoint. */
struct s_havok_collidable_shape_header
{
	char unknown0[0x10];
};

/* The recorder follows the link back to the collidable and then to its owning entity. */
struct s_havok_pair_collidable : s_havok_collidable_shape_header, s_havok_broadphase_pair_link
{
	char unknown14[0x20 - 0x14];
	s_havok_pair_owner_entity *owner;
};

/* The fixed body recorder keeps the islands it must update, in order of first encounter. */
struct s_havok_affected_island_list
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(s_havok_island_pair_queue *)

	/* Return the first matching index or NONE. */
	__forceinline long index_of(s_havok_island_pair_queue *group) const
	{
		long const &count = size;
		for (long i = 0; i < count; i++)
		{
			if (data[i] == group)
			{
				return i;
			}
		}
		return NONE;
	}

	/* Adds each island's queue only once. */
	__forceinline void add(s_havok_island_pair_queue *group)
	{
		if (index_of(group) == NONE)
		{
			append_copy(group);
		}
	}
};

/* The fixed body recorder starts with a listener, the tracked body and the list of affected islands.
   The dispatcher's callbacks are slot_1 and slot_2 of c_havok_pair_island_recorder. */
class c_havok_pair_recorder_view
{
public:
	long listener_vtable;
	s_havok_pair_collidable *body;
	s_havok_affected_island_list groups;

	/* The tracked body can occupy either position in the pair. */
	__forceinline s_havok_pair_collidable *other(s_havok_broadphase_collision_pair const *pair) const
	{
		s_havok_broadphase_pair_link *body_link = static_cast<s_havok_broadphase_pair_link *>(body);
		s_havok_broadphase_pair_link *link = pair->first == body_link ? pair->second : pair->first;
		return static_cast<s_havok_pair_collidable *>(link);
	}

	/* The two callbacks queue additions and removals separately on the other body's island. */
	void havok_recorder_queue_new_overlap(s_havok_broadphase_collision_pair const *pair);
	void havok_island_on_pair_removed(s_havok_broadphase_collision_pair const *pair);
};

#endif
