/* Actors in a clump share a list of props, the objects they know about. Each actor also has
   its own reference to each prop so it can track what it has noticed. */

#ifndef AI_CLUMPS_H
#define AI_CLUMPS_H

#include "base_definitions.h"

struct s_clump
{
	byte unknown0[0x10];
	short divisor;
	short team;
	long first_prop;
	long first_object;
	byte unknown1c[0x0a];
	short state;
	long state_time;
	byte unknown2c[4];
	byte has_seen_enemy;
	byte unknown31[0x0d];
	word casualty_count;
	byte unknown40[0x10];
};

/* In this view of g_props, type holds the object index and first_node starts the list of actor references. */
struct s_clump_prop
{
	byte unknown0[8];
	long type;
	byte unknownc[8];
	long next;
	long first_node;
	byte unknown1c[0x34 - 0x1c];
	bool was_search_result_announced;
	byte unknown35[0xc4 - 0x35];
};

/* Here next links entries in g_prop_references for the same prop across actors. */
struct s_clump_node
{
	byte unknown00[4];
	long actor_index;
	byte unknown08[0x14 - 0x8];
	long tracking_index;
	byte unknown18[0x24 - 0x18];
	short state;
	byte unknown26[0x34 - 0x26];
	long next;
	byte unknown38[0x3c - 0x38];
};
typedef char assert_clump_node_tracking_index[((long)&((s_clump_node *)0)->tracking_index == 0x14) ? 1 : -1];

/* The same iterator visits a clump's actors, a clump's props or the references of an actor or prop. */
struct s_iterator
{
	long index;
	long next;
};

long clump_find_object_prop(long clump_index, long prop_index);
void clump_actor_iterator_begin(long clump_index, s_iterator *iterator);
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);

/* In this view of g_actors, count is the actor's threat level and node_index is its target reference. */
struct s_clump_object
{
	byte unknown0[0x80];
	long next;
	byte unknown84[0x2a4];
	short count;
	byte unknown32a[0x338 - 0x32a];
	long node_index;
	byte unknown33c[0x888 - 0x33c];
};

#endif
