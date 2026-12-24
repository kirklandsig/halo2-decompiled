/* AI_CLUMPS.H: clump structures (guessed layout) */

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

/* the elements of g_prop_references (0x3c bytes) */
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

/* the iterator of clump_actor_iterator_begin (ai_clump_iterators.cpp) */
struct s_iterator
{
	long index;
	long next;
};

long clump_find_object_prop(long clump_index, long prop_index);
void clump_actor_iterator_begin(long clump_index, s_iterator *iterator);
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);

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
