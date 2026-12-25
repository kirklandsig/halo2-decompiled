/* The records of the squads, the squad groups and the actors, and the walks over the actors of a squad and
   the squads of a group. */

#ifndef SQUADS_H
#define SQUADS_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include <stddef.h>
#include "layout_checks.h"

/* The squad groups (g_squad_groups), 0x38 bytes each: a tree of groups, each with a list of squads. */
struct s_squad_group_datum
{
	byte unknown00[4];
	long first_child_index;
	long first_squad_index;
	long next_sibling_index;
	long parent_index;
	short order_index;
	byte has_own_order;
	byte unknown17;
	long order_start_time;
	union { short pending_order_index; word pending_order; };
	short order_delay_ticks;
	short dialogue_type;
	bool active;
	byte orders_initialized;
	short unit_count;
	short actor_count;
	byte has_active_members;
	byte unknown29;
	short initial_count;
	short combatant_count;
	byte unknown2e[2];
	real average_vitality;
	short maximum_alertness;
	byte unknown36[2];
};
CHECK_OFFSET(s_squad_group_datum, first_child_index, 0x4);
CHECK_OFFSET(s_squad_group_datum, first_squad_index, 0x8);
CHECK_OFFSET(s_squad_group_datum, next_sibling_index, 0xc);
CHECK_OFFSET(s_squad_group_datum, parent_index, 0x10);
CHECK_OFFSET(s_squad_group_datum, order_index, 0x14);
CHECK_OFFSET(s_squad_group_datum, has_own_order, 0x16);
CHECK_OFFSET(s_squad_group_datum, order_start_time, 0x18);
CHECK_OFFSET(s_squad_group_datum, pending_order_index, 0x1c);
CHECK_OFFSET(s_squad_group_datum, pending_order, 0x1c);
CHECK_OFFSET(s_squad_group_datum, order_delay_ticks, 0x1e);
CHECK_OFFSET(s_squad_group_datum, dialogue_type, 0x20);
CHECK_OFFSET(s_squad_group_datum, active, 0x22);
CHECK_OFFSET(s_squad_group_datum, orders_initialized, 0x23);
CHECK_OFFSET(s_squad_group_datum, unit_count, 0x24);
CHECK_OFFSET(s_squad_group_datum, actor_count, 0x26);
CHECK_OFFSET(s_squad_group_datum, has_active_members, 0x28);
CHECK_OFFSET(s_squad_group_datum, initial_count, 0x2a);
CHECK_OFFSET(s_squad_group_datum, combatant_count, 0x2c);
CHECK_OFFSET(s_squad_group_datum, average_vitality, 0x30);
CHECK_OFFSET(s_squad_group_datum, maximum_alertness, 0x34);

enum
{
	k_maximum_squad_groups = 100,
	k_squad_group_reference_flag = 0x40000000,
	k_maximum_squad_target_areas = 10,
	k_squad_orders_initialized_flag = 4,
	k_squad_in_combat_flag = 0x10,
	k_squad_own_order_bit = 6,
	k_squad_own_order_flag = 1 << k_squad_own_order_bit,
	k_squad_active_bit = 7,
	k_squad_active_flag = 1 << k_squad_active_bit,
	k_squad_update_statistics_flag = 0x100,
	k_squad_always_active_bit = 9
};

/* Each record in g_squads takes 0x98 bytes. A swarm counts as one actor in actor_count, but each
   creature contributes to both unit_count and swarm_creature_count. */
struct s_squad_datum
{
	short identifier;
	union
	{
		word flags;
		short signed_flags;
		byte flags_low;
		struct { byte unknown02; byte flags_high; };
		signed char signed_flags_low;
		struct
		{
			word is_blind : 1;
			word is_deaf : 1;
			word : 7;
			word is_always_active : 1;
			word : 6;
		};
	};
	real substitution_balance;
	short actor_count;
	short unit_count;
	short swarm_creature_count;
	byte unknown0e[2];
	real average_vitality;
	byte unknown14[2];
	short combatant_count;
	point3f position;
	short spawn_count;
	union { signed char maximum_alertness; byte alertness; };
	byte unknown27;
	short suspension_delay_ticks;
	short order_index;
	long order_start_time;
	union { byte target_area_count; signed char signed_area_count; char area_count; };
	byte unknown31;
	s_reference target_areas[k_maximum_squad_target_areas];
	byte unknown5a[2];
	long target_area_update_time;
	union { bool uses_alternate_areas; byte alternate_areas; };
	byte unknown61;
	union { short pending_order_index; word pending_order; };
	short order_delay_ticks;
	short dialogue_type;
	long first_actor_index;
	long parent_group_index;
	long first_vehicle_index;
	short next_squad_index;
	union { signed char team; byte team_byte; };
	byte unknown77;
	long activation_time;
	short inactive_ticks;
	short bsp_index;
	long target_object_index;
	dword enabled_types[5];        /* All 0x83 behavior types start enabled. */
};

CHECK_SIZE(s_squad_datum, 0x98);
CHECK_OFFSET(s_squad_datum, identifier, 0x0);
CHECK_OFFSET(s_squad_datum, flags, 0x2);
CHECK_OFFSET(s_squad_datum, signed_flags, 0x2);
CHECK_OFFSET(s_squad_datum, signed_flags_low, 0x2);
CHECK_OFFSET(s_squad_datum, flags_low, 0x2);
CHECK_OFFSET(s_squad_datum, flags_high, 0x3);
CHECK_OFFSET(s_squad_datum, substitution_balance, 0x4);
CHECK_OFFSET(s_squad_datum, unit_count, 0xa);
CHECK_OFFSET(s_squad_datum, position, 0x18);
CHECK_OFFSET(s_squad_datum, spawn_count, 0x24);
CHECK_OFFSET(s_squad_datum, maximum_alertness, 0x26);
CHECK_OFFSET(s_squad_datum, alertness, 0x26);
CHECK_OFFSET(s_squad_datum, suspension_delay_ticks, 0x28);
CHECK_OFFSET(s_squad_datum, order_index, 0x2a);
CHECK_OFFSET(s_squad_datum, order_start_time, 0x2c);
CHECK_OFFSET(s_squad_datum, target_area_count, 0x30);
CHECK_OFFSET(s_squad_datum, signed_area_count, 0x30);
CHECK_OFFSET(s_squad_datum, area_count, 0x30);
CHECK_OFFSET(s_squad_datum, target_areas, 0x32);
CHECK_OFFSET(s_squad_datum, target_area_update_time, 0x5c);
CHECK_OFFSET(s_squad_datum, alternate_areas, 0x60);
CHECK_OFFSET(s_squad_datum, uses_alternate_areas, 0x60);
CHECK_OFFSET(s_squad_datum, pending_order_index, 0x62);
CHECK_OFFSET(s_squad_datum, pending_order, 0x62);
CHECK_OFFSET(s_squad_datum, order_delay_ticks, 0x64);
CHECK_OFFSET(s_squad_datum, dialogue_type, 0x66);
CHECK_OFFSET(s_squad_datum, parent_group_index, 0x6c);
CHECK_OFFSET(s_squad_datum, next_squad_index, 0x74);
CHECK_OFFSET(s_squad_datum, team, 0x76);
CHECK_OFFSET(s_squad_datum, team_byte, 0x76);
CHECK_OFFSET(s_squad_datum, activation_time, 0x78);
CHECK_OFFSET(s_squad_datum, inactive_ticks, 0x7c);
CHECK_OFFSET(s_squad_datum, bsp_index, 0x7e);
CHECK_OFFSET(s_squad_datum, target_object_index, 0x80);
CHECK_OFFSET(s_squad_datum, enabled_types, 0x84);

/* The actors (g_actors), 0x888 bytes each. s_actor_view (actor_get in slot_handler.h) is another view of the
   same array. next_actor_index links the actors of a squad, or those of the unassigned list. */
struct s_actor_datum
{
	byte unknown000[7];
	bool swarm;                    /* For a swarm, swarm_index selects a record in g_swarms. */
	byte unknown008;
	bool is_awake;
	bool is_unassigned;
	bool flag00b;
	bool is_cleanup_eligible;
	byte unknown00d[0x18 - 0xd];
	long unit_index;
	long swarm_index;
	long next_actor_index;
	byte unknown024[0x30 - 0x24];
	long squad_index;
	long previous_squad_index;
	long starting_location_name;
	byte unknown03c[0x3e - 0x3c];
	short bsp_index;               /* This identifies the structure BSP for the actor's locations. */
	byte unknown040[0x54 - 0x40];
	long character_index;           /* This index selects the character tag. */
	byte unknown058[0x7c - 0x58];
	long clump_index;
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
	s_location object_location;
	byte unknown258[0x26c - 0x258];
	long vehicle_index;
	byte unknown270[0x306 - 0x270];
	short state_ticks;             /* actor_is_engaged_in_combat allows up to 20 seconds in ticks. */
	byte unknown308[0x328 - 0x308];
	short threat_level;
	byte unknown32a[0x3f4 - 0x32a];
	long location_record_index;    /* See src/dynamic_firing_points.cpp. */
	long location_record_owner_index;
	short location_record_update_count;
	byte unknown3fe[0x620 - 0x3fe];
	short fire_inhibit_ticks;
	byte unknown622[0x858 - 0x622];
	long first_command_script_index;
	long active_command_script_index;
	byte unknown860[0x888 - 0x860];
};
CHECK_OFFSET(s_actor_datum, starting_location_name, 0x38);
CHECK_OFFSET(s_actor_datum, previous_squad_index, 0x34);
CHECK_SIZE(s_squad_group_datum, 0x38);
CHECK_SIZE(s_actor_datum, 0x888);
CHECK_OFFSET(s_actor_datum, bsp_index, 0x3e);
CHECK_OFFSET(s_actor_datum, object_location, 0x250);
CHECK_OFFSET(s_actor_datum, threat_level, 0x328);
CHECK_OFFSET(s_actor_datum, location_record_index, 0x3f4);
CHECK_OFFSET(s_actor_datum, is_aggressive_pursuit, 0x225);
CHECK_OFFSET(s_actor_datum, character_index, 0x54);
CHECK_OFFSET(s_actor_datum, fire_inhibit_ticks, 0x620);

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
