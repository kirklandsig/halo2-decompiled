/* The records of the squads, the squad groups and the actors, and the walks over the actors of a squad and
   the squads of a group. */

#ifndef SQUADS_H
#define SQUADS_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include <stddef.h>

/* The squad groups (g_squad_groups), 0x38 bytes each: a tree of groups, each with a list of squads. */
struct s_squad_group_datum
{
	byte unknown00[4];
	long first_child_index;
	long first_squad_index;
	long next_sibling_index;
	long parent_index;
	byte unknown14[0x2c - 0x14];
	short combatant_count;
	byte unknown2e[0x38 - 0x2e];
};

/* Each record in g_squads takes 0x98 bytes. A swarm counts as one actor in actor_count, but each
   creature contributes to both unit_count and swarm_creature_count. */
struct s_squad_datum
{
	byte unknown00[2];
	word is_blind : 1;
	word is_deaf : 1;
	word : 7;
	word is_always_active : 1;
	word : 6;
	byte substitution_balance[4];
	short actor_count;
	short unit_count;
	short swarm_creature_count;
	byte unknown0e[2];
	real average_vitality;
	byte unknown14[2];
	short combatant_count;
	byte position[0x24 - 0x18];
	short spawn_count;
	byte alertness_and_orders[0x68 - 0x26];
	long first_actor_index;
	byte parent_group_index[0x70 - 0x6c];
	long first_vehicle_index;
	short next_squad_index;
	byte team_and_state[0x84 - 0x76];
	dword enabled_types[5];        /* All 0x83 behavior types start enabled. */
};

/* The actors (g_actors), 0x888 bytes each. s_actor_view (actor_get in slot_handler.h) is another view of the
   same array. next_actor_index links the actors of a squad, or those of the unassigned list. */
struct s_actor_datum
{
	byte unknown000[7];
	bool swarm;                    /* For a swarm, perception_index selects a record in g_swarms. */
	byte unknown008;
	bool active;
	bool is_unassigned;
	bool flag00b;
	bool is_cleanup_eligible;
	byte unknown00d[0x18 - 0xd];
	long unit_index;
	long perception_index;
	long next_actor_index;
	byte unknown024[0x30 - 0x24];
	long squad_index;
	byte previous_squad_index[0x38 - 0x34];
	long starting_location_name;
	byte unknown03c[0x3e - 0x3c];
	short bsp_index;               /* This identifies the structure BSP for the actor's locations. */
	byte unknown040[0x54 - 0x40];
	long character_index;           /* This index selects the character tag. */
	byte unknown058[0x7c - 0x58];
	long clump_object_index;
	byte unknown080[0x86 - 0x80];
	short alert_state;
	byte unknown088[0x223 - 0x88];
	bool use_close_approach;
	union
	{
		byte status_flags[0x228 - 0x224];
		struct
		{
			byte unknown224_0;
			/* For non-swarm actors, bit 0x20 of unit_flags at offset 0x134 mirrors this flag. */
			bool is_aggressive_pursuit;
			bool has_triggered_pursuit;
			byte unknown227;
		};
	};
	bool is_blind;
	byte unknown229[0x238 - 0x229];
	point3f position;
	byte unknown244[0x250 - 0x244];
	s_location location;
	byte unknown258[0x26c - 0x258];
	long vehicle_index;
	byte unknown270[0x306 - 0x270];
	short state_ticks;             /* actor_is_engaged_in_combat allows up to 20 seconds in ticks. */
	byte unknown308[0x328 - 0x308];
	short state_level;
	byte unknown32a[0x3f4 - 0x32a];
	long location_record_index;    /* See src/dynamic_firing_points.cpp. */
	long location_record_owner_index;
	short location_record_update_count;
	byte unknown3fe[0x620 - 0x3fe];
	short fire_delay_ticks;
	byte unknown622[0x858 - 0x622];
	long command_script_index;
	long active_command_script_index;
	byte unknown860[0x888 - 0x860];
};
typedef char assert_actor_datum_size[(sizeof(s_actor_datum) == 0x888) ? 1 : -1];
typedef char assert_actor_datum_bsp_index[(offsetof(s_actor_datum, bsp_index) == 0x3e) ? 1 : -1];
typedef char assert_actor_datum_location[(offsetof(s_actor_datum, location) == 0x250) ? 1 : -1];
typedef char assert_actor_datum_state_level[(offsetof(s_actor_datum, state_level) == 0x328) ? 1 : -1];
typedef char assert_actor_datum_location_record[(offsetof(s_actor_datum, location_record_index) == 0x3f4) ? 1 : -1];
typedef char assert_actor_datum_flag225[(offsetof(s_actor_datum, is_aggressive_pursuit) == 0x225) ? 1 : -1];
typedef char assert_actor_datum_character_index[(offsetof(s_actor_datum, character_index) == 0x54) ? 1 : -1];
typedef char assert_actor_datum_value620[(offsetof(s_actor_datum, fire_delay_ticks) == 0x620) ? 1 : -1];

extern s_record_pool *g_squad_groups;

inline s_squad_group_datum *squad_group_get(long squad_group_index)
{
	return (s_squad_group_datum *)g_squad_groups->data + (squad_group_index & 0xffff);
}

inline s_squad_datum *squad_get(long squad_index)
{
	return (s_squad_datum *)g_squads->data + (squad_index & 0xffff);
}

inline s_actor_datum *actor_datum_get(long actor_index)
{
	return (s_actor_datum *)g_actors->data + (actor_index & 0xffff);
}

/* A walk over the actors of a squad, or over the unassigned actors for NONE. It finds none while the ai is
   inactive. */
struct s_squad_actor_iterator
{
	long squad_index;
	long actor_index;
	long next_actor_index;
};

/* A walk over the squads of a squad group and of all the groups below it. */
struct s_squad_group_iterator
{
	s_squad_group_datum *group;
	s_squad_group_datum *root;
	long squad_index;
	long next_squad_index;
	long previous_squad_index;
};

/* The two steps of squad_begin_member_walk and squad_advance_member_cursor, for callers such as
   ai_reassign_squads_and_flocks that have them inline. */
inline void squad_actors_begin(s_squad_actor_iterator *iterator, long squad_index)
{
	if (g_ai_shared_state->active)
	{
		iterator->squad_index = squad_index;
		iterator->actor_index = NONE;
		if (squad_index == NONE)
			iterator->next_actor_index = g_ai_shared_state->first_unassigned_actor_index;
		else
			iterator->next_actor_index = squad_get(squad_index)->first_actor_index;
	}
}

inline s_actor_datum *squad_actors_next(s_squad_actor_iterator *iterator)
{
	s_actor_datum *actor = NULL;
	if (g_ai_shared_state->active && iterator->next_actor_index != NONE)
	{
		actor = actor_datum_get(iterator->next_actor_index);
		iterator->actor_index = iterator->next_actor_index;
		iterator->next_actor_index = actor->next_actor_index;
	}
	return actor;
}

void squad_begin_member_walk(s_squad_actor_iterator *iterator, long squad_index);
s_actor_datum *squad_advance_member_cursor(s_squad_actor_iterator *iterator);
void squad_group_begin_subtree_walk(s_squad_group_iterator *iterator, long squad_group_index);
s_squad_datum *squad_group_advance_subtree_cursor(s_squad_group_iterator *iterator);

#endif
