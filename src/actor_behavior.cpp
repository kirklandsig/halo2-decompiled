// @flags /O2 /arch:SSE /Gr
/* ACTOR_BEHAVIOR.CPP: the actor behavior stack and the callbacks of several
   behavior types (the SSE half; actor_behavior_x87.cpp has the rest).

   An actor runs up to four behavior slots, one per level (s_slot,
   slot_owner.h). g_actor_behavior_handler_table holds one handler per behavior type
   (slot_handler.h); the stack functions here find where a behavior goes,
   replace the levels from there down, and run the current behavior's
   updates through its handler. */

#include "base_definitions.h"
#include "ai_clumps.h"
#include "globals.h"
#include "slot_owner.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "data_array.h"
#include "ai_dialogue_requests.h"
#include "actor_movement_goals.h"
#include <string.h>
#include "actor_firing_position_request.h"
#include "actor_shared_records.h"
#include "actor_behavior.h"

/* the handlers by behavior type (slot_handler.h) */
extern s_slot_handler_2 g_actor_behavior_immediate_finish;
extern s_slot_handler_1 g_actor_behavior_command_script_handler;
extern s_slot_handler_2 g_actor_behavior_hold_position;
extern s_slot_handler_2 g_actor_behavior_follow_leader;
extern s_slot_handler_1 g_actor_behavior_wait_handler;
extern s_slot_handler_0 g_actor_behavior_smash_obstacle;
extern s_slot_handler_2 g_actor_behavior_shoot_obstacle;
extern s_slot_handler_2 g_actor_behavior_cover_wait;
extern s_slot_handler_2 g_actor_behavior_support_ally;
extern s_slot_handler_2 g_actor_behavior_flee_projectile;
extern s_slot_handler_1 g_actor_behavior_combat;
extern s_slot_handler_2 g_actor_behavior_ranged_attack;
extern s_slot_handler_2 g_actor_behavior_melee;
extern s_slot_handler_2 g_actor_behavior_leap_melee;
extern s_slot_handler_2x g_actor_behavior_stalk;
extern s_slot_handler_0 g_actor_behavior_infantry_grenade;
extern s_slot_handler_0 g_actor_behavior_vehicle_grenade;
extern s_slot_handler_2 g_actor_behavior_15_handler;
extern s_slot_handler_0 g_actor_behavior_squad_area_trigger;
extern s_slot_handler_0 g_actor_behavior_lone_aggression;
extern s_slot_handler_0 g_actor_behavior_threat_aggression;
extern s_slot_handler_1x g_actor_behavior_joint_search;
extern s_slot_handler_0 g_actor_behavior_inspect_trigger;
extern s_slot_handler_2 g_actor_behavior_shoot_blocker;
extern s_slot_handler_2 g_actor_behavior_suppressive_fire;
extern s_slot_handler_0 g_actor_behavior_grenade_probe;
extern s_slot_handler_2 g_actor_behavior_blocker_leap;
extern s_slot_handler_1 g_actor_behavior_target_search;
extern s_slot_handler_2 g_actor_behavior_inspect;
extern s_slot_handler_2 g_actor_behavior_track_target;
extern s_slot_handler_2x g_actor_behavior_share_sightings;
extern s_slot_handler_2 g_actor_behavior_search_area;
extern s_slot_handler_2 g_actor_behavior_after_search;
extern s_slot_handler_0 g_actor_behavior_request_support;
extern s_slot_handler_1 g_actor_behavior_cover_group;
extern s_slot_handler_2 g_actor_behavior_cover;
extern s_slot_handler_2 g_actor_behavior_peek;
extern s_slot_handler_2 g_actor_behavior_avoid_threat;
extern s_slot_handler_0 g_actor_behavior_evade_trigger;
extern s_slot_handler_0 g_actor_behavior_dive_trigger;
extern s_slot_handler_0 g_actor_behavior_cover_pressure;
extern s_slot_handler_0 g_actor_behavior_crouch_trigger;
extern s_slot_handler_0 g_actor_behavior_cover_melee;
extern s_slot_handler_0 g_actor_behavior_cover_proximity;
extern s_slot_handler_0 g_actor_behavior_cover_unreachable;
extern s_slot_handler_0 g_actor_behavior_cover_outmatched;
extern s_slot_handler_2x g_actor_behavior_cover_regroup;
extern s_slot_handler_1 g_actor_behavior_retreat_group;
extern s_slot_handler_0 g_actor_behavior_retreat_grenade;
extern s_slot_handler_2 g_actor_behavior_retreat;
extern s_slot_handler_1 g_actor_behavior_retreat_wait;
extern s_slot_handler_0 g_actor_behavior_retreat_shield;
extern s_slot_handler_0 g_actor_behavior_retreat_outmatched;
extern s_slot_handler_0 g_actor_behavior_retreat_leader;
extern s_slot_handler_0 g_actor_behavior_retreat_casualty;
extern s_slot_handler_0 g_actor_behavior_retreat_pressure;
extern s_slot_handler_0 g_actor_behavior_retreat_proximity;
extern s_slot_handler_0 g_actor_behavior_aggression;
extern s_slot_handler_0 g_actor_behavior_retreat_surprise;
extern s_slot_handler_0 g_actor_behavior_retreat_overheat;
extern s_slot_handler_1 g_actor_behavior_rally_group;
extern s_slot_handler_2x g_actor_behavior_joint_rally;
extern s_slot_handler_0 g_actor_behavior_rally_range;
extern s_slot_handler_0 g_actor_behavior_rally_threat;
extern s_slot_handler_0 g_actor_behavior_retreat_rally;
extern s_slot_handler_2x_6c g_actor_behavior_vehicle_enter;
extern s_slot_handler_0 g_actor_behavior_player_vehicle;
extern s_slot_handler_0 g_actor_behavior_vehicle_reentry;
extern s_slot_handler_0 g_actor_behavior_vehicle_seek;
extern s_slot_handler_2 g_actor_behavior_vehicle_board;
extern s_slot_handler_2 g_actor_behavior_vehicle_combat;
extern s_slot_handler_2 g_ai_driver_pursuit_slot;
extern s_slot_handler_2 g_actor_behavior_vehicle_ram;
extern s_slot_handler_2 g_actor_behavior_vehicle_reposition;
extern s_slot_handler_0 g_actor_behavior_cover_vehicle;
extern s_slot_handler_0 g_actor_behavior_cover_rear;
extern s_slot_handler_0 g_actor_behavior_cover_passenger;
extern s_slot_handler_2 g_actor_behavior_driver_evasion;
extern s_slot_handler_2 g_actor_behavior_vehicle_collect;
extern s_slot_handler_2 g_actor_behavior_vehicle_halt;
extern s_slot_handler_0 g_actor_behavior_vehicle_exit;
extern s_slot_handler_0 g_actor_behavior_vehicle_escape;
extern s_slot_handler_2x g_actor_behavior_vehicle_flip;
extern s_slot_handler_0 g_actor_behavior_vehicle_crouch;
extern s_slot_handler_0 g_actor_behavior_vehicle_patrol;
extern s_slot_handler_0 g_actor_behavior_vehicle_area;
extern s_slot_handler_1 g_actor_behavior_postcombat;
extern s_slot_handler_1 g_actor_behavior_postcombat_allies;
extern s_slot_handler_2 g_actor_behavior_ally_body;
extern s_slot_handler_2 g_actor_behavior_enemy_body;
extern s_slot_handler_2 g_actor_behavior_regroup;
extern s_slot_handler_1 g_actor_behavior_default_handler;
extern s_slot_handler_1 g_actor_behavior_standby;
extern s_slot_handler_2 g_actor_behavior_squad_area;
extern s_slot_handler_2 g_actor_behavior_6c_handler;
extern s_slot_handler_2 g_actor_behavior_patrol;
extern s_slot_handler_0 g_actor_behavior_never_trigger;
extern s_slot_handler_2 g_actor_behavior_group_pause;
extern s_slot_handler_1 g_actor_behavior_swarm_root;
extern s_slot_handler_2 g_actor_behavior_swarm_attack;
extern s_slot_handler_2 g_actor_behavior_swarm_hold_distance;
extern s_slot_handler_0 g_actor_behavior_swarm_claim_body;
extern s_slot_handler_2 g_actor_behavior_swarm_scatter;
extern s_slot_handler_2 g_actor_behavior_release_creature;
extern s_slot_handler_1 g_actor_behavior_group_assault;
extern s_slot_handler_2 g_actor_behavior_taunt;
extern s_slot_handler_0 g_actor_behavior_choose_weapon;
extern s_slot_handler_2 g_actor_behavior_vehicle_melee;
extern s_slot_handler_2x g_actor_behavior_formation;
extern s_slot_handler_2x g_actor_behavior_provoke_ally;
extern s_slot_handler_2 g_actor_behavior_impulse_reaction;
extern s_slot_handler_2 g_actor_behavior_path_recovery;
extern s_slot_handler_2 g_actor_behavior_deploy_weapon;

#if GAME_BUILD // retail's list of this behavior's 26 children; without it the actors would never try them
// verified at 0x46f848..0x46fa4f
s_slot_child g_actor_behavior_root_child_table[26] =
{
	{0x80, 1, NONE, {0}, 0, 0, 0},
	{0x4, 1, NONE, {0}, 0, 0, 0},
	{0x2f, 1, NONE, {0}, 0, 0, 0},
	{0x8, 1, NONE, {0}, 0, 0, 0},
	{0x38, 1, NONE, {0}, 0, 0, 0},
	{0x44, 1, NONE, {0}, 0, 0, 0},
	{0x3c, 1, NONE, {0}, 0, 0, 0},
	{0x3d, 1, NONE, {0}, 0, 0, 0},
	{0x40, 1, NONE, {0}, 0, 0, 0},
	{0x41, 1, NONE, {0}, 0, 0, 0},
	{0x2d, 1, NONE, {0}, 0, 0, 0},
	{0x5c, 1, NONE, {0}, 0, 0, 0},
	{0x5a, 1, NONE, {0}, 0, 0, 0},
	{0x5e, 1, NONE, {0}, 0, 0, 0},
	{0x5b, 1, 5, {0}, 1.0f, 0, 0},
	{0x2a, 1, NONE, {0}, 0, 0, 0},
	{0x4d, 1, 0, {0}, 0.5f, 0, 0},
	{0x4c, 1, NONE, {0}, 0, 0, 0},
	{0x4e, 1, NONE, {0}, 0, 0, 0},
	{0x5d, 1, NONE, {0}, 0, 0, 0},
	{0x59, 1, 6, {0}, 2.5f, 0, 0},
	{0xe, 1, NONE, {0}, 0, 0, 0},
	{0x58, 1, NONE, {0}, 0, 0, 0},
	{0x62, 1, NONE, {0}, 0, 0, 0},
	{0x68, 1, NONE, {0}, 0, 0, 0},
	{0x6a, 0, NONE, {0}, 0, 0, 0},
};
#endif

s_slot_handler_1 g_actor_behavior_root =
{
	{
		1, 1, NONE, -2, 0,
		actor_behavior_priority_minimum, actor_behavior_evaluate_continue, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
#if GAME_BUILD // the list above, which the checker's build leaves out
	actor_behavior_choose_prioritized, 26, g_actor_behavior_root_child_table // verified at 0x47e588..0x47e590
#else
	0, 0, 0
#endif
};

s_slot_handler_2 g_actor_behavior_idle =
{
	{
		2, 2, NONE, -2, 0,
		actor_behavior_priority_minimum, actor_behavior_evaluate_continue, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, 0
};

s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count] =
{
	NULL, &g_actor_behavior_root.head, &g_actor_behavior_idle.head, &g_actor_behavior_immediate_finish.head,
	&g_actor_behavior_command_script_handler.head, &g_actor_behavior_hold_position.head, &g_actor_behavior_follow_leader.head, &g_actor_behavior_wait_handler.head,
	(s_slot_handler *)&g_actor_behavior_smash_obstacle, &g_actor_behavior_shoot_obstacle.head, &g_actor_behavior_cover_wait.head, &g_actor_behavior_support_ally.head,
	&g_actor_behavior_flee_projectile.head, NULL, &g_actor_behavior_combat.head, &g_actor_behavior_ranged_attack.head,
	&g_actor_behavior_melee.head, &g_actor_behavior_leap_melee.head, &g_actor_behavior_stalk.base.head, (s_slot_handler *)&g_actor_behavior_infantry_grenade,
	(s_slot_handler *)&g_actor_behavior_vehicle_grenade, &g_actor_behavior_15_handler.head, (s_slot_handler *)&g_actor_behavior_squad_area_trigger, NULL,
	(s_slot_handler *)&g_actor_behavior_lone_aggression, (s_slot_handler *)&g_actor_behavior_threat_aggression, NULL, &g_actor_behavior_joint_search.base.head,
	(s_slot_handler *)&g_actor_behavior_inspect_trigger, &g_actor_behavior_shoot_blocker.head, &g_actor_behavior_suppressive_fire.head, (s_slot_handler *)&g_actor_behavior_grenade_probe,
	&g_actor_behavior_blocker_leap.head, NULL, &g_actor_behavior_target_search.head, &g_actor_behavior_inspect.head,
	&g_actor_behavior_track_target.head, &g_actor_behavior_share_sightings.base.head, &g_actor_behavior_search_area.head, &g_actor_behavior_after_search.head,
	(s_slot_handler *)&g_actor_behavior_request_support, NULL, &g_actor_behavior_cover_group.head, &g_actor_behavior_cover.head,
	&g_actor_behavior_peek.head, &g_actor_behavior_avoid_threat.head, (s_slot_handler *)&g_actor_behavior_evade_trigger, (s_slot_handler *)&g_actor_behavior_dive_trigger,
	(s_slot_handler *)&g_actor_behavior_cover_pressure, (s_slot_handler *)&g_actor_behavior_crouch_trigger, (s_slot_handler *)&g_actor_behavior_cover_melee, (s_slot_handler *)&g_actor_behavior_cover_proximity,
	(s_slot_handler *)&g_actor_behavior_cover_unreachable, (s_slot_handler *)&g_actor_behavior_cover_outmatched, &g_actor_behavior_cover_regroup.base.head, NULL,
	&g_actor_behavior_retreat_group.head, (s_slot_handler *)&g_actor_behavior_retreat_grenade, &g_actor_behavior_retreat.head, &g_actor_behavior_retreat_wait.head,
	(s_slot_handler *)&g_actor_behavior_retreat_shield, (s_slot_handler *)&g_actor_behavior_retreat_outmatched, (s_slot_handler *)&g_actor_behavior_retreat_leader, (s_slot_handler *)&g_actor_behavior_retreat_casualty,
	(s_slot_handler *)&g_actor_behavior_retreat_pressure, (s_slot_handler *)&g_actor_behavior_retreat_proximity, (s_slot_handler *)&g_actor_behavior_aggression, (s_slot_handler *)&g_actor_behavior_retreat_surprise,
	(s_slot_handler *)&g_actor_behavior_retreat_overheat, NULL, &g_actor_behavior_rally_group.head, &g_actor_behavior_joint_rally.base.head,
	(s_slot_handler *)&g_actor_behavior_rally_range, (s_slot_handler *)&g_actor_behavior_rally_threat, (s_slot_handler *)&g_actor_behavior_retreat_rally, NULL,
	&g_actor_behavior_vehicle_enter.base.head, (s_slot_handler *)&g_actor_behavior_player_vehicle, (s_slot_handler *)&g_actor_behavior_vehicle_reentry, (s_slot_handler *)&g_actor_behavior_vehicle_seek,
	&g_actor_behavior_vehicle_board.head, &g_actor_behavior_vehicle_combat.head, &g_ai_driver_pursuit_slot.head, &g_actor_behavior_vehicle_ram.head,
	&g_actor_behavior_vehicle_reposition.head, (s_slot_handler *)&g_actor_behavior_cover_vehicle, (s_slot_handler *)&g_actor_behavior_cover_rear, (s_slot_handler *)&g_actor_behavior_cover_passenger,
	&g_actor_behavior_driver_evasion.head, &g_actor_behavior_vehicle_collect.head, &g_actor_behavior_vehicle_halt.head, (s_slot_handler *)&g_actor_behavior_vehicle_exit,
	(s_slot_handler *)&g_actor_behavior_vehicle_escape, &g_actor_behavior_vehicle_flip.base.head, (s_slot_handler *)&g_actor_behavior_vehicle_crouch, (s_slot_handler *)&g_actor_behavior_vehicle_patrol,
	(s_slot_handler *)&g_actor_behavior_vehicle_area, NULL, &g_actor_behavior_postcombat.head, &g_actor_behavior_postcombat_allies.head,
	&g_actor_behavior_ally_body.head, &g_actor_behavior_enemy_body.head, &g_actor_behavior_regroup.head, NULL,
	&g_actor_behavior_default_handler.head, NULL, &g_actor_behavior_standby.head, &g_actor_behavior_squad_area.head,
	&g_actor_behavior_6c_handler.head, &g_actor_behavior_patrol.head, (s_slot_handler *)&g_actor_behavior_never_trigger, NULL,
	&g_actor_behavior_group_pause.head, NULL, &g_actor_behavior_swarm_root.head, &g_actor_behavior_swarm_attack.head,
	&g_actor_behavior_swarm_hold_distance.head, (s_slot_handler *)&g_actor_behavior_swarm_claim_body, &g_actor_behavior_swarm_scatter.head, &g_actor_behavior_release_creature.head,
	&g_actor_behavior_group_assault.head, &g_actor_behavior_taunt.head, NULL, (s_slot_handler *)&g_actor_behavior_choose_weapon,
	&g_actor_behavior_vehicle_melee.head, NULL, &g_actor_behavior_formation.base.head, &g_actor_behavior_provoke_ally.base.head,
	&g_actor_behavior_impulse_reaction.head, &g_actor_behavior_path_recovery.head, &g_actor_behavior_deploy_weapon.head
};

#define ACTOR_BEHAVIOR_OWNER(actor_index) ((s_slot_owner_entry *)(g_actors->data + ((actor_index) & 0xffff) * sizeof(s_slot_owner_entry)))

/* the level a behavior of the given type goes to below the given level: one
   below the nearest level that holds the type's parent (or type 4), or
   NONE when that is past the last level */
/* (the plain loop with a break does not match) */
// @retail 0x1a8080
short actor_behavior_get_insert_level(short type, s_slot_owner_entry *owner, short level)
{
	short result = -1;
	short parent_type = g_actor_behavior_handler_table[type]->wanted_type;

	if (parent_type != -1)
	{
		while (level >= 0)
		{
			short level_type = owner->slots[level].type;
			if (level_type == parent_type || level_type == 4)
				goto found;
			level--;
		}
		level = 0;
		goto done;
	found:
		if (level == -1)
			level = 0;
	}
done:
	if (level < 3)
		result = level + 1;
	return result;
}

/* starts a behavior of the given type at the given level: stops the
   behaviors at that level and below, then fills the level from the given
   state (or just the type) */
// @retail 0x1a80e0
bool actor_behavior_start_at_level(long actor_index, short type, s_slot *state, short level)
{
	s_slot_owner_entry *owner = ACTOR_BEHAVIOR_OWNER(actor_index);
	s_slot_handler *handler = g_actor_behavior_handler_table[type];
	bool started;

	if (state)
		state->type = type;
	if (handler->start)
		started = handler->start(actor_index, state);
	else
		started = true;
	if (started)
	{
		short i;
		for (i = owner->current; i >= level; i--)
		{
			s_slot *slot = &owner->slots[i];
			t_slot_proc stop = g_actor_behavior_handler_table[slot->type]->stop;
			if (stop)
				stop(actor_index, i < 4 ? slot : 0);
			slot->type = -1;
			slot->state = 1;
		}
		owner->current = level;
		if (level < 4)
		{
			s_slot *slot = &owner->slots[level];
			if (slot)
			{
				if (state)
				{
					if (handler->kind == 1)
						state->child_index = -1;
					*slot = *state;
				}
				else
				{
					slot->type = type;
				}
				slot->state = 0;
				slot->time = g_game_time_globals->game_time;
			}
		}
	}
	return started;
}

/* records a request in the first free of the actor's three entries, or in
   place of the one with the lowest priority below the new one */
// @retail 0x1a8220
bool actor_behavior_queue_request(long actor_index, short type, short field8, long priority, short field4, short field6, short field2)
{
	short chosen = -1;
	bool result = false;
	s_slot_owner_entry *owner = ACTOR_BEHAVIOR_OWNER(actor_index);
	short lowest_priority = (short)priority;
	short i = 0;

	do
	{
		s_slot_entry *entry = &owner->entries[i];
		if (entry->type == -1)
		{
			chosen = i;
			break;
		}
		if (entry->priority < lowest_priority)
		{
			lowest_priority = entry->priority;
			chosen = i;
		}
		i++;
	}
	while (i < 3);

	if (chosen != -1)
	{
		s_slot_entry *entry = &owner->entries[chosen];
		entry->type = type;
		entry->remaining_ticks = field8;
		entry->group_index = field4;
		entry->priority = (short)priority;
		entry->reference_behavior_type = field6;
		entry->insertion_mode = field2;
		result = true;
	}
	return result;
}

/* runs the current behavior's update44, if it has one */
// @retail 0x1a82d0
void actor_behavior_current_update44(long actor_index)
{
	s_slot_owner_entry *owner = ACTOR_BEHAVIOR_OWNER(actor_index);
	s_slot *slot = &owner->slots[owner->current];
	s_slot_handler_2 *handler = (s_slot_handler_2 *)g_actor_behavior_handler_table[slot->type];

	if (handler->head.kind == 2 && handler->on_behavior_tick)
		handler->on_behavior_tick(actor_index, slot);
}

/* runs the current behavior's update48, if it has one */
// @retail 0x1a8320
void actor_behavior_current_update48(long actor_index)
{
	s_slot_owner_entry *owner = ACTOR_BEHAVIOR_OWNER(actor_index);
	s_slot *slot = &owner->slots[owner->current];
	s_slot_handler_2 *handler = (s_slot_handler_2 *)g_actor_behavior_handler_table[slot->type];

	if (handler->head.kind == 2 && handler->on_control_update)
		handler->on_control_update(actor_index, slot);
}

/* the priority of behaviors that may always run */
// @retail 0x1a8370
short __stdcall actor_behavior_priority_minimum(long)
{
	return 1;
}

/* the default behavior's start */
// @retail 0x1a8380
bool __stdcall actor_behavior_default_start(long actor_index, s_slot *)
{
	ACTOR_BEHAVIOR_OWNER(actor_index)->readiness_mode = 4;
	return true;
}

/* the default behavior (group 0x68) and its children */
s_slot_child g_actor_behavior_default_children[3] =
{
	{0x5f, 0, NONE, {0}, 0, 0, 0},
	{0x60, 1, NONE, {0}, 0, 0, 0},
	{5, 0, 0, {0}, 0, 0, 0},
};

s_slot_handler_1 g_actor_behavior_default_handler =
{
	{
		0x68, 1, 0, -2, 0,
		actor_behavior_priority_minimum, actor_behavior_evaluate_continue, actor_behavior_default_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_choose_prioritized, 3, g_actor_behavior_default_children
};

bool __stdcall actor_hold_position(long actor_index);
bool __stdcall actor_set_firing_position_goal(long actor_index, short type, s_reference reference, byte *scratch, bool unknown);
void __stdcall actor_behavior_3a_update48(long actor_index, s_slot *slot);

/* behavior 0x3a's update48 (its handler is in actor_behavior_retreat.cpp): the
   actor moves to the slot's reference until it has one it can follow, or
   gives it up when its unit has fought too long or the player's team is
   its enemy */
// @retail 0x1b0110
void __stdcall actor_behavior_3a_update48(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_behavior_3a_data *state = (s_actor_behavior_3a_data *)slot;

	actor->aiming_mode = 4;
	actor->aiming_direction_type = 0;
	actor->firing_override_flags[1] = true;
	actor->animation_mode_flags[0] = true;
	actor->should_crouch_at_rest = true;
	actor->unknown446[2] = true;
	actor->should_weave = true;
	s_reference reference = state->reference;

	if (REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		actor_hold_position(actor_index);
	}
	else if (actor->can_update_path)
	{
		if (actor_set_firing_position_goal(actor_index, 4, reference, NULL, false))
		{
			actor_claim_firing_position(actor_index, state->reference);
			actor->can_reuse_firing_position = state->reference_flag;
		}
		else if (actor->path_exclusion_mask > 4 || team_is_enemy(actor->team, 1))
		{
			if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
			{
				actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
				actor_hold_position(actor_index);
				actor_claim_firing_position(actor_index, g_firing_position_none);
			}
			state->reference = g_firing_position_none;
			state->gave_up = true;
		}
	}
}

/* the squared distance from b to a */
static inline real actor_behavior_distance_squared3d(point3f const *a, point3f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real dz = a->z - b->z;

	return dz * dz + dy * dy + dx * dx;
}

void __stdcall actor_behavior_64_update48(long actor_index, s_slot *slot);

/* behavior 0x64's update48 (its handler is in actor_behavior_postcombat.cpp): the
   actor walks to the slot's point and, once there, faces its prop */
// @retail 0x1b3c60
void __stdcall actor_behavior_64_update48(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_behavior_64_data *state = (s_actor_behavior_64_data *)slot;
	s_path_node_position *destination = &state->destination;
	real distance_squared;

	if (destination->output_index == NONE)
	{
		vector3f offset;

		offset.i = actor->position.x - destination->point.x;
		offset.j = actor->position.y - destination->point.y;
		offset.k = actor->position.z - destination->point.z;

		real sum = offset.i * offset.i;
		sum += offset.k * offset.k;
		sum += offset.j * offset.j;
		distance_squared = sum;
	}
	else
	{
		point3f point;

		path_point_get_world_position(destination, &point);
		distance_squared = actor_behavior_distance_squared3d(&actor->position, &point);
	}
	if (state->radius * state->radius > distance_squared)
		actor_hold_position(actor_index);
	if (state->prop_index != NONE)
	{
		if (distance_squared < 4.0f)
		{
			if (!state->vocalized)
			{
				ai_dialogue_request_actor_line(0x37, actor_index, NULL, prop_node_get(state->prop_index)->object_index, NONE);
				state->vocalized = true;
			}
			state->arrived = true;
			actor->aiming_mode = 3;
			actor->aiming_direction_type = 1;
			actor->aiming_target.object_index = state->prop_index;
			actor->looking_mode = 2;
			actor->looking_direction_type = 1;
			actor->looking_target.object_index = state->prop_index;
			actor->unknown444 = NONE;
			actor->should_crouch_at_rest = true;
			actor->should_crouch_while_moving = false;
			actor->wants_to_fire = false;
		}
		else
		{
			actor->aiming_mode = 2;
			actor->aiming_direction_type = 2;
			actor->wants_to_fire = false;
		}
	}
}

void actor_reset_movement_goal(long index);
void *actor_get_character_wait_range(long actor_index);

bool __stdcall actor_behavior_6c_start(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_6c_update40(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_wait_start(long actor_index, s_slot *slot);
short __stdcall actor_behavior_wait_choose(long actor_index, short level, t_slot_choice_argument active);

/* behavior 0x6c's start: the unit gets request 0x2c, the point counter and
   the actor's movement state start over */
// @retail 0x1bcee0
bool __stdcall actor_behavior_6c_start(long actor_index, s_slot *slot)
{
	s_unit_request request;

	memset(&request, 0, sizeof(request));
	long unit_index = actor_get(actor_index)->unit_index;
	request.type = 0x2c;
	unit_request_dispatch(unit_index, &request);
	((s_counter_behavior_state *)slot)->counter = 0;
	actor_reset_state(actor_index);
	return true;
}

/* behavior 0x6c's evaluate: when the actor reaches a point it stops and
   heads for the next; it never finishes by itself */
// @retail 0x1bcf90
short __stdcall actor_behavior_6c_evaluate(long actor_index, s_slot *slot, bool active)
{
	if (actor_get(actor_index)->route_status == 2)
	{
		s_counter_behavior_state *state = (s_counter_behavior_state *)slot;

		actor_reset_movement_goal(actor_index);
		state->counter++;
	}
	return g_actor_behavior_result_continue;
}

/* behavior 0x6c's update48: the actor looks along g_real_math_forward3d */
// @retail 0x1bd1e0
void __stdcall actor_behavior_6c_update48(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = 4;
	actor->aiming_direction_type = 4;
	actor->aiming_target.vector = *g_real_math_forward3d;
}

/* behavior group 7's evaluate: it finishes when its ticks run out */
// @retail 0x1bd330
short __stdcall actor_behavior_wait_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_counter_behavior_state *state = (s_counter_behavior_state *)slot;
	short result = g_actor_behavior_result_continue;

	if (--state->counter <= 0)
		result = g_actor_behavior_result_none;
	return result;
}

/* behavior group 7's choice: the default choice, and the actor stops (and
   faces its prop if it has one) */
// @retail 0x1bd350
short __stdcall actor_behavior_wait_choose(long actor_index, short level, t_slot_choice_argument active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = actor_behavior_choose_prioritized(actor_index, level, active);

	actor_hold_position(actor_index);
	if (actor->prop_index != NONE)
	{
		actor->aiming_mode = 4;
		actor->aiming_direction_type = 2;
	}
	return result;
}

s_slot_handler_2 g_actor_behavior_6c_handler =
{
	{
		0x6c, 2, NONE, -2, 0,
		actor_behavior_priority_high, actor_behavior_6c_evaluate, actor_behavior_6c_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_6c_update40, 0, actor_behavior_6c_update48
};

/* the children of behavior group 7 */
s_slot_child g_actor_behavior_wait_children[1] =
{
	{2, 0, NONE, {0}, 0.0f, 0, 0},
};

s_slot_handler_1 g_actor_behavior_wait_handler =
{
	{
		7, 1, 0, -2, 0,
		actor_behavior_priority_high, actor_behavior_wait_evaluate, actor_behavior_wait_start, slot_proc_nothing, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_wait_choose, 1, g_actor_behavior_wait_children
};

/* behavior group 7's start: unless the actor is at +0x328 level 12 or more,
   it waits a random time from its character's range (half of it from level
   10), and starts only when that is at least a tick */
// @retail 0x1bd230
bool __stdcall actor_behavior_wait_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_counter_behavior_state *state = (s_counter_behavior_state *)slot;

	if (actor->threat_level < 12)
	{
		s_character_wait_range *range = (s_character_wait_range *)actor_get_character_wait_range(actor_index);

		if (range && range->upper > 0.0f)
		{
			state->counter = (short)real_to_long(random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, range->lower, range->upper) * g_game_time_globals->ticks_per_second);
			if (state->counter > 0)
			{
				if (actor->threat_level >= 10)
					state->counter /= 2;
				result = true;
			}
		}
	}

	return result;
}


void __stdcall actor_claim_firing_position(long actor_index, s_reference reference);
bool __stdcall actor_plan_path(long actor_index, long unknown);

/* clears the actor's movement command */
PRIVATE __forceinline void actor_move_command_clear(s_actor_move_command *command)
{
	command->mode = 0;
	command->mode_changed = false;
	command->arrival_speed = 0.0f;
	command->speed_scale = 0.0f;
	command->arrival_radius = 0.0f;
	command->target_radius = 0.0f;
	command->uses_arrival_plane = false;
	command->has_arrival_facing = false;
	command->target_object_index = NONE;
	command->is_cover_goal = false;
}

/* orders the actor to move to the point, unless it already moves to within
   0.1 of it */
PRIVATE __forceinline void actor_walk_toward_point(long actor_index, s_path_node_position const *destination)
{
	s_actor_view *actor = actor_get(actor_index);
	if (!actor->is_flying)
		actor_reset_movement_goal(actor_index);
	else
	{
		actor_claim_firing_position(actor_index, g_firing_position_none);
		if (actor->goal_type == 2 && actor->goal_sector_index == NONE &&
			!(path_point_distance_squared(destination, &actor->goal_target) > 0.1f * 0.1f))
		{
			if (actor->can_update_path && !actor->has_attempted_path_search)
				actor_plan_path(actor_index, 0);
		}
		else
		{
			actor_reset_movement_goal(actor_index);
			actor_move_command_clear((s_actor_move_command *)&actor->goal_type);
			actor->goal_target = *destination;
			actor->goal_type = 2;
			actor->can_pass_through = true;
			actor->goal_sector_index = NONE;
			actor->target_object_index = NONE;
			if (actor->is_flying)
				actor->flight_steering_mode = 0;
			actor_plan_path(actor_index, 0);
		}
	}
}

/* behavior 0x6c's update40: unless the actor is moving, it heads for the
   point the counter picks among those firing_position_collect_candidates finds */
// @retail 0x1bcfd0
bool __stdcall actor_behavior_6c_update40(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (!actor->has_valid_path || actor->route_status != 1)
	{
		s_firing_position_request request;
		s_firing_position_candidate_view points[512];
		memset(&request, 0, sizeof(request));
		request.uses_flight_paths = true;
		short point_count = firing_position_collect_candidates(actor_index, points, 512, &request);
		if (point_count > 0)
		{
			s_counter_behavior_state *state = (s_counter_behavior_state *)slot;
			if (state->counter >= point_count)
				state->counter = 0;
			point3f position;
			s_path_node_position destination;
			path_point_get_world_position(*(s_path_node_position const **)points[state->counter].location, &position);
			destination.point = position;
			destination.output_index = NONE;
			actor_walk_toward_point(actor_index, &destination);
		}
	}
	return true;
}

/* behavior 0x50's update48 (its handler is in actor_behavior_vehicle_board.cpp): the
   actor looks at the slot's point, when it has one */
// @retail 0x1c0230
void __stdcall actor_behavior_50_update48(long actor_index, s_slot *slot)
{
	s_actor_behavior_50_data *state = (s_actor_behavior_50_data *)slot;

	if (state->has_look_point)
	{
		s_actor_view *actor = actor_get(actor_index);

		actor->aiming_mode = 4;
		actor->aiming_direction_type = 4;
		actor->aiming_target.point = state->look_point;
	}
}

short actor_behavior_find_level(long actor_index, short type);
void actor_reset_movement_goal(long index);

/* sets the value of the actor's behavior 0x82, if it runs one, and clears
   the actor's flag at +0x22a */
// @retail 0x1c1540
void actor_behavior_record_deployed_weapon(long actor_index, long value)
{
	s_actor_view *actor = actor_get(actor_index);
	long level = actor_behavior_find_level(actor_index, 0x82);

	if (level != NONE)
	{
		((s_actor_behavior_82_data *)&actor->slots[level])->value = value;
	}
	actor->has_deployable_weapon = false;
}

/* behavior 0x15's priority: 3 while the actor's flag at +0x223 is set */
// @retail 0x1c1590
short __stdcall actor_behavior_15_priority(long actor_index)
{
	short result = 0;

	if (actor_get(actor_index)->is_close_approach_enabled)
	{
		result = 3;
	}
	return result;
}

/* behavior 0x15's start: the actor's movement state starts over and the
   behavior takes the actor's prop */
// @retail 0x1c15c0
bool __stdcall actor_behavior_15_start(long actor_index, s_slot *slot)
{
	s_actor_behavior_15_data *state = (s_actor_behavior_15_data *)slot;
	s_actor_view *actor = actor_get(actor_index);

	actor_reset_state(actor_index);
	state->repositioned = false;
	state->prop_index = actor->prop_index;
	actor->reduces_target_bonus = true;
	actor_refresh_target_scores(actor_index);
	return true;
}

/* behavior 0x15's stop */
// @retail 0x1c1640
void __stdcall actor_behavior_15_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->reduces_target_bonus = false;
}

/* behavior 0x15's evaluate: it finishes when the actor's flag at +0x223
   clears; it starts over when the actor's prop changes, and stops the
   actor when the prop comes within 2.5 (or, after a search, goes past
   3.75) */
// @retail 0x1c1670
short __stdcall actor_behavior_15_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_behavior_15_data *state = (s_actor_behavior_15_data *)slot;
	short result = g_actor_behavior_result_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *prop;

	if (!actor->is_close_approach_enabled)
	{
		result = g_actor_behavior_result_none;
	}
	else
	{
	prop = prop_node_get(actor->prop_index);
	if (actor->prop_index != state->prop_index)
	{
		state->prop_index = actor->prop_index;
		state->repositioned = false;
		state->settled = false;
		actor_reset_movement_goal(actor_index);
	}
	if (state->repositioned)
	{
		if (prop->distance > 3.75f)
		{
			actor_reset_movement_goal(actor_index);
			state->repositioned = false;
			state->settled = false;
		}
	}
	else if (2.5f > prop->distance)
	{
		actor_reset_movement_goal(actor_index);
	}
	}
	return result;
}

/* steps a prop index along its list */
static inline s_prop_node_view *actor_behavior_prop_next(long *prop_index)
{
	s_prop_node_view *prop = 0;

	if (*prop_index != NONE)
	{
		prop = prop_node_get(*prop_index);
		*prop_index = prop->next_index;
	}
	return prop;
}

/* behavior 0x15's update40: past 5 from its prop the actor moves toward
   it; once close (or after a search) it searches for a position kept 3.75
   from the positions of all its props of type 1, and moves there */
// @retail 0x1c1730
bool __stdcall actor_behavior_15_update40(long actor_index, s_slot *slot)
{
	s_actor_behavior_15_data *state = (s_actor_behavior_15_data *)slot;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->can_update_path)
	{
		s_prop_node_view *prop = prop_node_get(actor->prop_index);

		if (prop->distance > 5.0f)
		{
			if (actor_set_prop_goal(actor_index, actor->prop_index, 0.0f, 0))
			{
				actor->arrival_radius_override = 2.5f;
			}
		}
		else if (state->repositioned || 1.75f > prop->distance)
		{
			byte *buffer = ai_scratch_buffer_get();
			s_prop_search search;
			long prop_index;
			long other_actor_index;
			bool flag;
			s_firing_position_candidate_view entry;
			s_reference reference;

			memset(&search, 0, sizeof(search));
			search.type = 0;
			s_prop_node_view *other;

			prop_index = actor_get(actor_index)->first_prop_index;
			while ((other = actor_behavior_prop_next(&prop_index)) != 0 && search.point_count < 32)
			{
				if (other->type == 1)
				{
					s_prop_position_state *other_state = (s_prop_position_state *)prop_node_state(other);

					search.points[search.point_count].position = other_state->position;
					search.points[search.point_count].weight = 3.75f;
					search.point_count++;
				}
			}
			reference = firing_position_search_with_fallback(&search, actor_index, &entry, &other_actor_index, buffer, &flag);
			if (!REFERENCE_EQUAL(reference, g_firing_position_none))
			{
				actor_adopt_firing_position(actor_index, reference, other_actor_index, buffer, flag, true);
			}
			state->repositioned = true;
			ai_scratch_buffer_release(buffer);
		}
	}
	return true;
}

/* behavior 0x15's update48: the actor faces its prop, and sets its flags
   at +0x449 and +0x483 (and +0x44a within 2.5) until it has settled */
// @retail 0x1c18f0
void __stdcall actor_behavior_15_update48(long actor_index, s_slot *slot)
{
	s_actor_behavior_15_data *state = (s_actor_behavior_15_data *)slot;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *prop = prop_node_get(actor->prop_index);

	actor->aiming_mode = 4;
	actor->aiming_direction_type = 2;
	if (!state->settled && (!state->repositioned || !(1.25f > prop->distance)))
	{
		if (2.5f > prop->distance)
		{
			actor->should_crouch_while_moving = true;
		}
		actor->uses_half_throttle = true;
		actor->should_crouch_at_rest = true;
	}
	else
	{
		state->settled = true;
		actor->should_crouch_at_rest = true;
	}
}

/* the release callback (release28) of behaviors 0x15, 0x50, 0x64 and
   others: a prop is going away, and the slot forgets it if it is its own */
// @retail 0x1c1990
void __stdcall actor_behavior_release_prop(long actor_index, s_slot *slot, long prop_index)
{
	s_actor_behavior_15_data *state = (s_actor_behavior_15_data *)slot;

	if (state->prop_index == prop_index)
	{
		state->prop_index = NONE;
	}
}

s_slot_handler_2 g_actor_behavior_15_handler =
{
	{
		0x15, 2, 0, -2, 0,
		actor_behavior_15_priority, actor_behavior_15_evaluate, actor_behavior_15_start, actor_behavior_15_stop, NONE, {0},
		0, actor_behavior_release_prop, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_15_update40, slot_proc_nothing, actor_behavior_15_update48
};
