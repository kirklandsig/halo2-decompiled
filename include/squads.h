/* Defines the records and walks for AI squad groups, squads and their actors.
   Start with s_squad_datum for a squad's members, orders and statistics.
   s_squad_group_datum links groups into a tree. Each squad links its actors and vehicles.
   Unassigned actors use a separate list. The iterators below s_actor_datum walk these lists and the tree.
   Times are game ticks and NONE ends each list or marks an absent order, target or parent. */

#ifndef SQUADS_H
#define SQUADS_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include <stddef.h>
#include "layout_checks.h"

enum
{
	k_maximum_squad_groups = 100,
	k_squad_group_reference_flag = 0x40000000, // marks a group where an index can name a squad or a group
	k_maximum_squad_target_areas = 10,

	// s_squad_datum::flags
	k_squad_orders_initialized_flag = 4,
	k_squad_saw_player_flag = 8, // Set when a member sees a player.
	k_squad_in_combat_flag = 0x10,
	// Cleared when a member's target is not an ally. Nothing sets or tests it by this name, so its meaning is open.
	k_squad_clear_on_nonallied_prop_flag = 0x20,
	k_squad_own_order_bit = 6,
	k_squad_own_order_flag = 1 << k_squad_own_order_bit,
	k_squad_active_bit = 7,
	k_squad_active_flag = 1 << k_squad_active_bit,
	k_squad_update_statistics_flag = 0x100,
	k_squad_always_active_bit = 9
};

/* The high word of a squad index holds the salt, a value that distinguishes successive occupants
   of the same pool slot. It is zero in an index that contains only the slot number. */
#define k_squad_identifier_mask 0xffff0000

/* A group in g_squad_groups. It holds the group's order and the totals from its own squads and all child groups.
   The walk that adds up the totals uses s_squad_group_totals to match the original's loads. */
struct s_squad_group_datum
{
	short salt;
	byte unknown02[2];
	long first_child_index;
	long first_squad_index;
	long next_sibling_index;
	long parent_index;
	short order_index;
	byte has_own_order; // Zero for an inherited order.
	byte unknown17;
	long order_start_time;
	union
	{
		short pending_order_index;
		word pending_order;
	};
	short order_delay_ticks; // Set to NONE when an order is assigned, then counts down a pending change.
	short dialogue_type; // Line for the pending order, or NONE.
	bool active; // Stays set once a descendant wakes.
	byte orders_initialized;

	/* Unit, actor and combatant counts are NONE until the first group totals are computed. */
	short unit_count;
	short actor_count;
	byte in_combat; // The combat trigger tests whether any squad is in combat.
	byte unknown29;
	short initial_count; // Unit count from the update before combatants last appeared, or the new count if there was none. Nothing reads it by this name.
	short combatant_count;
	byte unknown2e[2];
	real average_vitality;
	short maximum_alertness;
	byte unknown36[2];
};
CHECK_SIZE(s_squad_group_datum, 0x38);
CHECK_OFFSET(s_squad_group_datum, salt, 0x0);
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
CHECK_OFFSET(s_squad_group_datum, in_combat, 0x28);
CHECK_OFFSET(s_squad_group_datum, initial_count, 0x2a);
CHECK_OFFSET(s_squad_group_datum, combatant_count, 0x2c);
CHECK_OFFSET(s_squad_group_datum, average_vitality, 0x30);
CHECK_OFFSET(s_squad_group_datum, maximum_alertness, 0x34);

/* A squad in g_squads: its actors and vehicles, its order and the areas it fights in, and the counts that
   squad_update_statistics keeps. A swarm counts as one actor in actor_count, but each creature
   contributes to both unit_count and swarm_creature_count. */
struct s_squad_datum
{
	short salt;
	union
	{
		word flags;
		short signed_flags;
		byte flags_low;
		struct
		{
			byte unknown02; // Same byte as flags_low.
			byte flags_high;
		};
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
	real substitution_balance; // How often a substitute took the place of the squad's character, minus the sum of the probabilities.
	short actor_count;
	short unit_count;
	short swarm_creature_count;
	byte unknown0e[2];
	real average_vitality;
	byte unknown14[2];
	short combatant_count;
	point3f position; // Sum of actor positions multiplied by unit_count.
	short spawn_count; // Successful actor spawns.
	signed char maximum_alertness;
	byte unknown27;
	short suspension_delay_ticks; // Counts down to when the squad is put to sleep. Reset to five seconds while a wake condition holds.
	short order_index;
	long order_start_time;
	signed char target_area_count;
	byte unknown31;
	/* Each reference stores the zone in entry_index and the area in block_or_type. */
	s_reference target_areas[k_maximum_squad_target_areas];
	byte unknown5a[2];
	long target_area_update_time; // NONE until the first selection.
	bool uses_alternate_areas;
	byte unknown61;
	union
	{
		short pending_order_index;
		word pending_order;
	};
	short order_delay_ticks; // NONE when no transition is pending.
	short dialogue_type; // Line for the pending order, or NONE.
	long first_actor_index;
	long parent_group_index;
	long first_vehicle_index;
	short next_squad_index;
	union
	{
		signed char team;
		byte team_byte;
	};
	byte unknown77;
	long activation_time; // NONE before the first wake.
	short inactive_ticks; // A visible order area can wake the squad for the first 20 seconds without resetting this.
	short bsp_index; // The section of the level (structure BSP) of the squad. NONE until bound to a loaded one.
	long target_object_index;
	dword enabled_types[NUMBEROF(g_actor_behavior_allowed_types)]; // One bit per behavior, initially all set.
};

CHECK_SIZE(s_squad_datum, 0x98);
CHECK_OFFSET(s_squad_datum, salt, 0x0);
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
CHECK_OFFSET(s_squad_datum, suspension_delay_ticks, 0x28);
CHECK_OFFSET(s_squad_datum, order_index, 0x2a);
CHECK_OFFSET(s_squad_datum, order_start_time, 0x2c);
CHECK_OFFSET(s_squad_datum, target_area_count, 0x30);
CHECK_OFFSET(s_squad_datum, target_areas, 0x32);
CHECK_OFFSET(s_squad_datum, target_area_update_time, 0x5c);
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

/* An actor in g_actors as the squad code reads it, with its squad links and status flags.
   Its clump is a group of nearby actors on the same team that share what they know about objects.
   s_actor_view in actor_datum.h is the same record with the behavior slots and commands. */
struct s_actor_datum
{
	short salt;
	byte unknown002[5];
	bool is_swarm;                 /* For a swarm, swarm_index selects a record in g_swarms. */
	byte needs_reactivation;
	bool is_awake;
	bool is_unassigned;
	bool unassigned_actor_flag; // Scripts can set this only while the actor is unassigned. Nothing reads it by this name, so its effect is unknown.
	bool is_cleanup_eligible;
	byte unknown00d[0x18 - 0xd];
	long unit_index;
	long swarm_index;
	long next_actor_index; // Next in the squad or the unassigned list.
	byte unknown024[0x30 - 0x24];
	long squad_index;
	long intended_squad_index; // Squad an unassigned actor should join when it can activate, or NONE.
	long starting_location_name; // String ID from the scenario placement.
	bool is_awaiting_squad; // It looks for a squad nearby (actor_update_squad_reassignment).
	byte unknown03d;
	short bsp_index;               /* This identifies the section of the level (structure BSP) for the actor's locations. */
	byte unknown040[0x54 - 0x40];
	long character_index;           /* This index selects the character tag. */
	byte unknown058[0x7c - 0x58];
	long clump_index;
	byte unknown080[0x86 - 0x80];
	short alert_state;
	byte unknown088[0x223 - 0x88];
	bool is_close_approach_enabled;
	union
	{
		byte status_flags[0x228 - 0x224];
		struct
		{
			byte avoids_vehicles;
			/* For non-swarm actors, unit_flags also records aggressive pursuit. */
			bool is_pursuing_aggressively;
			bool has_handled_pursuit_action;
			byte reached_firing_position_flag;
		};
	};
	bool is_blind;
	byte unknown229[0x238 - 0x229];
	point3f position;
	vector3f object_forward;
	s_location object_location;
	byte unknown258[0x26c - 0x258];
	long vehicle_index;
	byte unknown270[0x306 - 0x270];
	short combat_inactivity_ticks; /* An actor can still count as engaged for 20 seconds. */
	byte unknown308[0x328 - 0x308];
	short threat_level;
	byte unknown32a[0x3f4 - 0x32a];
	long dynamic_firing_points_index;    /* Set of dynamic firing points the actor uses, or NONE. */
	long dynamic_firing_set_owner_index; // The object that these points lie around, or NONE.
	short dynamic_firing_set_failed_update_ticks; // Ticks of failed updates. Passing the attachment test resets the count.
	byte unknown3fe[0x620 - 0x3fe];
	short fire_inhibit_ticks;
	byte unknown622[0x858 - 0x622];
	long first_command_script_index;
	long active_command_script_index;
	byte unknown860[0x888 - 0x860];
};
CHECK_OFFSET(s_actor_datum, starting_location_name, 0x38);
CHECK_OFFSET(s_actor_datum, intended_squad_index, 0x34);
CHECK_OFFSET(s_actor_datum, is_awaiting_squad, 0x3c);
CHECK_SIZE(s_actor_datum, 0x888);
CHECK_OFFSET(s_actor_datum, salt, 0);
CHECK_OFFSET(s_actor_datum, object_forward, 0x244);
CHECK_OFFSET(s_actor_datum, bsp_index, 0x3e);
CHECK_OFFSET(s_actor_datum, object_location, 0x250);
CHECK_OFFSET(s_actor_datum, threat_level, 0x328);
CHECK_OFFSET(s_actor_datum, dynamic_firing_points_index, 0x3f4);
CHECK_OFFSET(s_actor_datum, is_pursuing_aggressively, 0x225);
CHECK_OFFSET(s_actor_datum, character_index, 0x54);
CHECK_OFFSET(s_actor_datum, fire_inhibit_ticks, 0x620);

/* A walk over g_squads. When the walk sets squad_index, it gives the pool slot without the salt.
   next_squad_record in squad_management.cpp leaves this field untouched. It keeps the slot in records.index. */
struct s_squad_pool_iterator
{
	s_squad_datum *squad;
	s_record_pool_iterator records;
	long squad_index;
};

/* A walk over the actors of a squad, or over the unassigned actors for NONE. It finds none while the AI is
   inactive. */
struct s_squad_actor_iterator
{
	long squad_index;
	long actor_index;
	long next_actor_index;
};

/* A walk over every squad of a group and of the groups below it, children before parents. */
struct s_squad_group_iterator
{
	s_squad_group_datum *group;
	s_squad_group_datum *root;
	long squad_index;
	long next_squad_index;
	long previous_squad_index; // NONE until the second squad in the walk.
};

extern s_record_pool *g_squad_groups;

/* These three return the group, squad or actor with the given index. They use its low word alone and check
   neither the salt nor for NONE. */
inline s_squad_group_datum *squad_group_get(long squad_group_index)
{
	return (s_squad_group_datum *)g_squad_groups->data + (squad_group_index & k_record_pool_index_mask);
}

inline s_squad_datum *squad_get(long squad_index)
{
	return (s_squad_datum *)g_squads->data + (squad_index & k_record_pool_index_mask);
}

inline s_actor_datum *actor_datum_get(long actor_index)
{
	return (s_actor_datum *)g_actors->data + (actor_index & k_record_pool_index_mask);
}

/* Starts a walk over the actors of a squad, or over the unassigned actors for NONE. While the AI is inactive it
   leaves the iterator alone, and the next step ends the walk.
   This and squad_actors_next are squad_begin_member_walk and squad_advance_member_cursor again, for
   callers such as ai_reassign_squads_and_flocks that have them inline in the original. */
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

/* Return the next actor of the walk, or NULL at the end or while the AI is inactive. The walk already
   holds the actor after it, so the returned one can leave the list. */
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

/* Start a walk over the squad's actors or, for NONE, over the unassigned ones. While the AI is inactive the
   iterator stays as it is. */
void squad_begin_member_walk(s_squad_actor_iterator *iterator, long squad_index);

/* Return the next actor of the walk, or NULL at the end or while the AI is inactive. */
s_actor_datum *squad_advance_member_cursor(s_squad_actor_iterator *iterator);

/* Start a walk over the squads of a group and of all groups below it. It descends to the first group without
   children, so that children come before their parent. */
void squad_group_begin_subtree_walk(s_squad_group_iterator *iterator, long squad_group_index);

/* Return the next squad of the walk, or NULL after those of the group it started with. */
s_squad_datum *squad_group_advance_subtree_cursor(s_squad_group_iterator *iterator);

#endif
