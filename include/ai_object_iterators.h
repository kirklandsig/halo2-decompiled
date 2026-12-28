/* The record of a swarm and the walk over its creatures. Start at s_swarm, then see
   swarm_creature_iterator_next at the end.
   One actor controls a swarm. Its creatures form a chain through the AI data on each object. */

#ifndef AI_OBJECT_ITERATORS_H
#define AI_OBJECT_ITERATORS_H

#include "base_definitions.h"
#include "slot_handler.h"
#include "layout_checks.h"

/* The low half of a swarm's handle is its place in g_swarms. */
enum { k_swarm_datum_index_mask = 0xffff };

/* A swarm in g_swarms: its actor, the head of its chain of creatures, its recent deaths and the place
   where it gathers.
   The position is the average of its creatures' positions. The first creature to gather saves
   that position in gather_position. Any creature following a different order invalidates it. */
struct s_swarm
{
	byte unknown00[4];
	long actor_index;                 /* the actor that drives the swarm, or NONE without a leader */
	point3f position;
	short creature_count;
	short initial_creature_count;     /* successful spawns at placement, used to calculate swarm health */
	long first_creature_index;        /* NONE for an empty swarm, otherwise follow next_creature_index */
	/* The death count resets when scattering ends or more than 2 seconds pass without a death. */
	short recent_death_count;
	byte unknown1e[2];
	long last_death_time;             /* game time of the last death, in ticks */
	point3f gather_position;
	bool gather_position_valid;
	bool spawn_slot_reference;        /* a spawn slot may still name this swarm */
	byte unknown32[2];
};
CHECK_SIZE(s_swarm, 0x34);
CHECK_OFFSET(s_swarm, first_creature_index, 0x18);
CHECK_OFFSET(s_swarm, spawn_slot_reference, 0x31);

/* The part of an object record that says what controls a creature and where its AI data lies, along with the
   object's links and type.
   The object links lead to siblings and children. The swarm link is in the object's AI data. */
struct s_object_controller_view
{
	byte unknown000[0xc];
	long next_object_index; /* next sibling, or NONE */
	long first_child_index; /* NONE if childless */
	byte unknown014[0x19 - 0x14];
	byte ai_combat_flags;
	byte unknown01a[0xaa - 0x1a];
	byte type;
	byte unknownab[0x134 - 0xab];
	union
	{
		dword unit_flags;
		dword controller_type; /* For a creature, e_creature_controller_type in creature_datum.h. Zero selects a swarm. */
	};
	short ai_size;
	short ai_offset; /* byte offset from the creature to s_object_ai_data for the swarm controller */
};
CHECK_OFFSET(s_object_controller_view, controller_type, 0x134);
CHECK_OFFSET(s_object_controller_view, ai_size, 0x138);

/* A walk over the creatures of one swarm.
   Start next_index at the first creature. Each successful call to swarm_creature_iterator_next leaves
   the returned creature's object index in index and advances next_index along the swarm's chain. */
struct s_swarm_creature_iterator
{
	long next_index; /* NONE at the end */
	long index;
};

extern s_record_pool *g_swarms;

/* Returns the swarm in the place that the low half of the handle names, without checking the rest. */
inline s_swarm *swarm_get(long swarm_handle)
{
	return (s_swarm *)(g_swarms->data + (swarm_handle & k_swarm_datum_index_mask) * sizeof(s_swarm));
}

/* Returns the object seen as s_object_controller_view. */
inline s_object_controller_view *object_controller_view_get(long object_index)
{
	return (s_object_controller_view *)object_get(object_index);
}

/* Return the index in g_swarms, or NONE when the actor has no swarm. */
inline long actor_swarm_index(long actor_index)
{
	return actor_get(actor_index)->swarm_index;
}

/* Return the next creature in the swarm and save its object index in the iterator.
   Return NULL at the end. A creature without AI data ends the chain after this step. */
s_object_controller_view *swarm_creature_iterator_next(s_swarm_creature_iterator *iterator);

#endif
