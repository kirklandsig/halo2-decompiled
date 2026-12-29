/* Records for queuing pair changes on islands when a fixed body enters or leaves the world.
   A pair is two collidables whose bounding boxes overlap. A change adds or removes a pair.
   A collidable is the part of a body that holds its collision shape and pair link.
   An island groups bodies that the solver processes together.
   The recorder itself is c_havok_pair_island_recorder in pair_island_recorder.h. It skips other fixed bodies.
   It queues each remaining pair change on the other body's island and lists each affected island once. */

#ifndef HAVOK_PAIR_RECORDER_H
#define HAVOK_PAIR_RECORDER_H

#include "havok_collidable_body.h"
#include "layout_checks.h"
#include "havok_growable_array.h"

/* Two collidables whose bounding boxes start or stop overlapping.
   Both additions and removals use links embedded in the two collidables. */
struct s_havok_broadphase_collision_pair
{
	struct s_havok_broadphase_pair_link *first;
	struct s_havok_broadphase_pair_link *second;
};

HAVOK_GROWABLE_ARRAY(s_havok_removed_pair_array, s_havok_broadphase_collision_pair);

/* An island seen through its queue of pairs that stop overlapping. */
class c_havok_island_pair_removals
{
public:
	char island_fields_before_pairs[0x8c];
	s_havok_removed_pair_array pairs;

	/* Appends a copy of the pair to the queue. */
	void havok_island_queue_pair_removal(s_havok_broadphase_collision_pair const *pair);
};

CHECK_OFFSET(c_havok_island_pair_removals, pairs, 0x8c);

HAVOK_GROWABLE_ARRAY(island_pair_additions, s_havok_broadphase_collision_pair);

/* An island seen through its queue of added pairs.
   The recorder keeps this island pointer for both queues. Insertion drains the additions at
   0x80 through pairs and removal uses s_havok_island_pending_removals at 0x8c. */
struct s_havok_island_pair_queue
{
	char island_fields_before_pairs[0x80];
	island_pair_additions pairs;
};

/* The body that owns a collidable. The recorder skips fixed owners and queues other changes on the owner's
   island. */
struct s_havok_pair_owner_entity
{
	char entity_fields_before_fixed[0x40];
	bool fixed;
	char padding_after_fixed[3];
	s_havok_island_pair_queue *island;
};

/* The pair link is the first word of the collidable's broad-phase handle, also called the endpoint.
   The recorder uses only its address. */
struct s_havok_broadphase_pair_link
{
	long sweep_box_index;
};

/* The part of a collidable that precedes its pair link. The dispatcher steps back by this header
   to reach the collidable from its endpoint before it calls the pair filter. */
struct s_havok_collidable_shape_header
{
	s_havok_collidable_body body;
};

/* The recorder splits s_havok_world_collidable from havok_shape_owner.h at the pair link so a cast
   from the link can recover the collidable and its owner. type is the collidable's kind in havok_pair_dispatch.h. */
struct s_havok_pair_collidable : s_havok_collidable_shape_header, s_havok_broadphase_pair_link
{
	long object_id;
	long type;
	long filter;
	s_havok_pair_owner_entity *owner;
};

CHECK_SIZE(s_havok_collidable_shape_header, 0x10);
CHECK_OFFSET(s_havok_pair_collidable, owner, 0x20);

/* The callbacks append islands here. The recorder starts with space for four island pointers
   inside the recorder itself. On release, s_havok_recorded_island_array reads capacity_and_flags
   as unsigned and frees the storage only if the high bit is clear. */
struct s_havok_affected_island_list
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(s_havok_island_pair_queue *)

	/* Return the first matching index or NONE. */
	__forceinline long index_of(s_havok_island_pair_queue *island) const
	{
		long const &count = size;
		for (long i = 0; i < count; i++)
		{
			if (data[i] == island)
			{
				return i;
			}
		}
		return NONE;
	}

	/* Adds each island's queue only once. */
	__forceinline void add(s_havok_island_pair_queue *island)
	{
		if (index_of(island) == NONE)
		{
			append_copy(island);
		}
	}
};

/* The fixed body recorder starts with a listener, the tracked body and the list of affected islands.
   The dispatcher calls pair_added and pair_removed on c_havok_pair_island_recorder. */
class c_havok_pair_recorder_view
{
public:
	long listener_vtable;
	s_havok_pair_collidable *body;
	s_havok_affected_island_list islands;

	/* Return the collidable paired with the tracked body.
	   The tracked body can occupy either position in the pair. */
	__forceinline s_havok_pair_collidable *other(s_havok_broadphase_collision_pair const *pair) const
	{
		s_havok_broadphase_pair_link *body_link = static_cast<s_havok_broadphase_pair_link *>(body);
		s_havok_broadphase_pair_link *link = pair->first == body_link ? pair->second : pair->first;
		return static_cast<s_havok_pair_collidable *>(link);
	}
};

#endif
