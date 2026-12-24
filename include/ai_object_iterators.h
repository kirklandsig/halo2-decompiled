/* What the ai needs to walk over the creatures of a swarm: the swarm's record, its creatures as objects, and
   the iterator. The names call a swarm a perception. */

#ifndef AI_OBJECT_ITERATORS_H
#define AI_OBJECT_ITERATORS_H

#include "base_definitions.h"
#include "slot_handler.h"

/* The swarms (elements of 0x34 bytes, s_swarm in swarm.h). An actor that drives a swarm holds its index at
   +0x1c. object_index below is the first creature of the swarm. */
extern s_record_pool *g_swarms;

struct s_perception_datum
{
	byte unknown00[0x18];
	long object_index;
	short recent_loss_count;
	byte unknown1e[0x34 - 0x1e];
};

inline s_perception_datum *perception_get(long index)
{
	return (s_perception_datum *)(g_swarms->data + (index & 0xffff) * sizeof(s_perception_datum));
}

/* The object links lead to siblings and children. The swarm link is in the object's AI data. */
struct s_handler_object_view
{
	byte unknown000[0xc];
	long next_object_index;
	long first_child_index;
	byte unknown014[0x19 - 0x14];
	byte combat_restrictions;
	byte unknown01a[0xaa - 0x1a];
	byte type;
	byte unknownab[0x134 - 0xab];
	dword creature_controller_type;
	byte unknown138[0x13a - 0x138];
	short ai_offset;
};

inline s_handler_object_view *handler_object_get(long object_index)
{
	return (s_handler_object_view *)object_get(object_index);
}

/* For a swarm controller, perception_index selects the swarm in g_swarms. */
struct s_handler_actor_view
{
	byte unknown000[0x1c];
	long perception_index;
	byte unknown020[0x888 - 0x20];
};

inline long actor_perception_index(long actor_index)
{
	return ((s_handler_actor_view *)actor_get(actor_index))->perception_index;
}

/* Start next_index at the first creature. Each successful call to swarm_creature_iterator_next leaves
   the returned creature's object index in index and advances next_index along the swarm's chain. */
struct s_ai_object_iterator
{
	long next_index;
	long index;
};

s_handler_object_view *swarm_creature_iterator_next(s_ai_object_iterator *iterator);

#endif
