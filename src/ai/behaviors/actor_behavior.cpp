// @flags /O2 /arch:SSE /Gr
// Lists every behavior of actors, the characters the game controls, in g_actor_behavior_handler_table.
// The file also starts behaviors, queues requests for them, runs the callbacks of the one that is active and
// has the callbacks of a few behaviors.
// Begin at actor_behavior_start_at_level, which replaces running behaviors.
// An actor runs a stack of up to four behaviors, each with its own state slot. Groups choose children
// for the next level, though a child that needs a different parent can start higher on the stack.
// The deepest action can direct movement and set controls.
// actor_behavior_choice.cpp tries queued requests alongside a group's children. A trigger can propose
// another behavior or act directly, as when throwing a grenade.
// The callbacks follow the handler table. The default group, the point circuit, the wait and the close
// approach also have their handlers here. Retreat, body visits, boarding and weapon deployment have only
// one function each here. Their handlers are in actor_behavior_retreat.cpp, actor_behavior_postcombat.cpp,
// actor_behavior_vehicle_board.cpp and actor_behavior_deploy_weapon.cpp.
// The last callback, actor_behavior_release_prop, serves several behaviors.
// Callbacks cast a slot to read their own fields after its common header. The evaluators here ignore
// candidate_slot_byte, the low byte of the proposed slot's address.
// A prop reference records what the actor knows about an object or swarm.

#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "globals.h"
#include "actor_behavior_slots.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "data_array.h"
#include "ai_dialogue_requests.h"
#include "actor_movement_goals.h"
#include <string.h>
#include "actor_firing_position_request.h"
#include "actor_shared_records.h"
#include "actor_behavior.h"

#include "path_node_bindings.h"
#include "actor_behavior_immediate_finish.h"
#include "actor_behavior_command_script.h"
#include "actor_behavior_hold_position.h"
#include "actor_behavior_follow_leader.h"
#include "actor_behavior_flee_projectile.h"
#include "actor_behavior_smash_obstacle.h"
#include "actor_behavior_shoot_object.h"
#include "actor_behavior_cover_wait.h"
#include "actor_behavior_combat.h"
#include "actor_behavior_melee.h"
#include "actor_behavior_stalk.h"
#include "actor_behavior_rally.h"
#include "actor_behavior_joint_search.h"
#include "actor_behavior_retreat_triggers.h"
#include "actor_behavior_postcombat.h"
#include "actor_behavior_suppressive_fire.h"
#include "actor_behavior_blocker_leap.h"
#include "actor_behavior_target_search.h"
#include "actor_behavior_inspect.h"
#include "actor_behavior_track_target.h"
#include "actor_behavior_share_sightings.h"
#include "actor_behavior_cover_triggers.h"
#include "actor_behavior_retreat_group.h"
#include "actor_behavior_take_cover.h"
#include "actor_behavior_evasion.h"
#include "actor_behavior_cover_regroup.h"
#include "actor_behavior_retreat.h"
#include "actor_behavior_vehicle_enter.h"
#include "actor_behavior_vehicle_board.h"
#include "actor_behavior_vehicle_crew.h"
#include "actor_driver_pursuit_and_ramming.h"
#include "actor_behavior_vehicle_flip.h"
#include "actor_behavior_squad_area.h"
#include "actor_behavior_patrol.h"
#include "actor_behavior_group_pause.h"
#include "swarm_behaviors.h"
#include "actor_behavior_release_creature.h"
#include "actor_behavior_group_assault.h"
#include "actor_behavior_taunt.h"
#include "actor_behavior_vehicle_melee.h"
#include "actor_behavior_formation.h"
#include "actor_behavior_provoke_ally.h"
#include "actor_behavior_impulse_reaction.h"
#include "actor_behavior_path_recovery.h"
#include "actor_behavior_deploy_weapon.h"
#include "actor_path_movement.h"
#include "character_tag_accessors.h"
#include "ai.h"
#include "actor_path_planning.h"
#include "actor_threat_assessment.h"
#include "ai_team_sides.h"
#include "props.h"
#include "object_script_values.h"
#include "port_differences.h"

enum
{
	_player_vehicle_timer = 0,
	_vehicle_exit_timer = 5,
	_vehicle_collect_timer = 6,
	_dialogue_visit_ally_body = 0x37,
	k_retreat_path_exclusion_limit = 4,
	_ignore_firing_direction = 1
};

#define k_vehicle_exit_check_delay_seconds 1.0f
#define k_player_vehicle_delay_seconds 0.5f
#define k_vehicle_collect_delay_seconds 2.5f
#define k_body_visit_distance_squared 4.0f
#define k_flight_goal_tolerance 0.1f
#define k_approach_distance 5.0f
#define k_approach_radius 2.5f
#define k_reposition_distance 1.75f
#define k_resume_approach_distance 3.75f
#define k_enemy_distance_bonus_radius 3.75f
#define k_settle_distance 1.25f

extern s_slot_group_handler g_actor_behavior_wait;
extern s_slot_action_handler g_actor_behavior_close_approach;
extern s_slot_group_handler g_actor_behavior_default;
extern s_slot_action_handler g_actor_behavior_point_circuit;

/* The root's default children in trial order. The actor's class can add or replace them.
   Each row gives the child, whether it can interrupt the running child, an actor timer or NONE, and
   a delay in seconds. More than that delay must pass since any child last set the same timer.
   s_slot_child names the fields.
   The console's program has the same table in its data. The matching build compares code alone and leaves it out.
   There the fields choose, child_count and children of g_actor_behavior_root are zero.
   In the root and idle handlers below the table, the NONE (-1) after the kind is the mask. It allows
   every alert state and movement mode. */
#if GAME_BUILD
s_slot_child g_actor_behavior_root_child_table[] =
{
	{_behavior_impulse_reaction, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_command_script, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_dive_trigger, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_smash_obstacle, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_retreat_group, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_retreat_overheat, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_retreat_shield, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_retreat_outmatched, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_retreat_pressure, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_retreat_proximity, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_avoid_threat, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_vehicle_escape, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_vehicle_halt, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_vehicle_crouch, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_vehicle_exit, k_child_can_interrupt_flag, _vehicle_exit_timer, {0}, k_vehicle_exit_check_delay_seconds, 0, 0},
	{_behavior_cover_group, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_player_vehicle, k_child_can_interrupt_flag, _player_vehicle_timer, {0}, k_player_vehicle_delay_seconds, 0, 0},
	{_behavior_vehicle_enter, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_vehicle_reentry, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_vehicle_flip, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_vehicle_collect, k_child_can_interrupt_flag, _vehicle_collect_timer, {0}, k_vehicle_collect_delay_seconds, 0, 0},
	{_behavior_combat, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_driver_evasion, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_after_combat, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_default, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	{_behavior_standby, 0, NONE, {0}, 0, 0, 0},
};
#endif

s_slot_group_handler g_actor_behavior_root =
{
	{
		_behavior_top, _slot_group, NONE, k_initial_decision_stamp, 0,
		actor_behavior_priority_minimum, actor_behavior_evaluate_continue, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	/* choose, child_count and children */
	PORT_OR_CONSOLE(actor_behavior_choose_prioritized, 0),
	PORT_OR_CONSOLE((long)NUMBEROF(g_actor_behavior_root_child_table), 0),
	PORT_OR_CONSOLE(g_actor_behavior_root_child_table, 0)
};

s_slot_action_handler g_actor_behavior_idle =
{
	{
		_behavior_at_rest, _slot_action, NONE, k_initial_decision_stamp, 0,
		actor_behavior_priority_minimum, actor_behavior_evaluate_continue, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, 0
};

// Behavior numbers index this table directly. Empty entries keep later handlers at their assigned indices.
// Triggers share the handler's first five fields, so their entries cast the trigger itself to a handler.
// The default, wait and close approach handlers start with zero masks, which allow no state.
// Startup supplies their allowed alert states and movement modes. See the mask initializers in port_startup_values.h.
s_slot_handler *g_actor_behavior_handler_table[k_slot_type_count] =
{
	/* 0x00 */ NULL,
	/* 0x01 */ &g_actor_behavior_root.head,
	/* 0x02 */ &g_actor_behavior_idle.head,
	/* 0x03 */ &g_actor_behavior_immediate_finish.head,
	/* 0x04 */ &g_actor_behavior_command_script.head,
	/* 0x05 */ &g_actor_behavior_hold_position.head,
	/* 0x06 */ &g_actor_behavior_follow_leader.head,
	/* 0x07 */ &g_actor_behavior_wait.head,
	/* 0x08 */ (s_slot_handler *)&g_actor_behavior_smash_obstacle,
	/* 0x09 */ &g_actor_behavior_shoot_obstacle.head,
	/* 0x0a */ &g_actor_behavior_cover_wait.head,
	/* 0x0b */ &g_actor_behavior_support_ally.head,
	/* 0x0c */ &g_actor_behavior_flee_projectile.head,
	/* 0x0d */ NULL,
	/* 0x0e */ &g_actor_behavior_combat.head,
	/* 0x0f */ &g_actor_behavior_ranged_attack.head,
	/* 0x10 */ &g_actor_behavior_melee.head,
	/* 0x11 */ &g_actor_behavior_leap_melee.head,
	/* 0x12 */ &g_actor_behavior_stalk.base.head,
	/* 0x13 */ (s_slot_handler *)&g_actor_behavior_infantry_grenade,
	/* 0x14 */ (s_slot_handler *)&g_actor_behavior_vehicle_grenade,
	/* 0x15 */ &g_actor_behavior_close_approach.head,
	/* 0x16 */ (s_slot_handler *)&g_actor_behavior_squad_area_trigger,
	/* 0x17 */ NULL,
	/* 0x18 */ (s_slot_handler *)&g_actor_behavior_lone_aggression,
	/* 0x19 */ (s_slot_handler *)&g_actor_behavior_threat_aggression,
	/* 0x1a */ NULL,
	/* 0x1b */ &g_actor_behavior_joint_search.base.head,
	/* 0x1c */ (s_slot_handler *)&g_actor_behavior_inspect_trigger,
	/* 0x1d */ &g_actor_behavior_shoot_blocker.head,
	/* 0x1e */ &g_actor_behavior_suppressive_fire.head,
	/* 0x1f */ (s_slot_handler *)&g_actor_behavior_grenade_probe,
	/* 0x20 */ &g_actor_behavior_blocker_leap.head,
	/* 0x21 */ NULL,
	/* 0x22 */ &g_actor_behavior_target_search.head,
	/* 0x23 */ &g_actor_behavior_inspect.head,
	/* 0x24 */ &g_actor_behavior_track_target.head,
	/* 0x25 */ &g_actor_behavior_share_sightings.base.head,
	/* 0x26 */ &g_actor_behavior_search_area.head,
	/* 0x27 */ &g_actor_behavior_after_search.head,
	/* 0x28 */ (s_slot_handler *)&g_actor_behavior_request_support,
	/* 0x29 */ NULL,
	/* 0x2a */ &g_actor_behavior_cover_group.head,
	/* 0x2b */ &g_actor_behavior_cover.head,
	/* 0x2c */ &g_actor_behavior_peek.head,
	/* 0x2d */ &g_actor_behavior_avoid_threat.head,
	/* 0x2e */ (s_slot_handler *)&g_actor_behavior_evade_trigger,
	/* 0x2f */ (s_slot_handler *)&g_actor_behavior_dive_trigger,
	/* 0x30 */ (s_slot_handler *)&g_actor_behavior_cover_pressure,
	/* 0x31 */ (s_slot_handler *)&g_actor_behavior_crouch_trigger,
	/* 0x32 */ (s_slot_handler *)&g_actor_behavior_cover_melee,
	/* 0x33 */ (s_slot_handler *)&g_actor_behavior_cover_proximity,
	/* 0x34 */ (s_slot_handler *)&g_actor_behavior_cover_unreachable,
	/* 0x35 */ (s_slot_handler *)&g_actor_behavior_cover_outmatched,
	/* 0x36 */ &g_actor_behavior_cover_regroup.base.head,
	/* 0x37 */ NULL,
	/* 0x38 */ &g_actor_behavior_retreat_group.head,
	/* 0x39 */ (s_slot_handler *)&g_actor_behavior_retreat_grenade,
	/* 0x3a */ &g_actor_behavior_retreat.head,
	/* 0x3b */ &g_actor_behavior_retreat_wait.head,
	/* 0x3c */ (s_slot_handler *)&g_actor_behavior_retreat_shield,
	/* 0x3d */ (s_slot_handler *)&g_actor_behavior_retreat_outmatched,
	/* 0x3e */ (s_slot_handler *)&g_actor_behavior_retreat_leader,
	/* 0x3f */ (s_slot_handler *)&g_actor_behavior_retreat_casualty,
	/* 0x40 */ (s_slot_handler *)&g_actor_behavior_retreat_pressure,
	/* 0x41 */ (s_slot_handler *)&g_actor_behavior_retreat_proximity,
	/* 0x42 */ (s_slot_handler *)&g_actor_behavior_aggression,
	/* 0x43 */ (s_slot_handler *)&g_actor_behavior_retreat_surprise,
	/* 0x44 */ (s_slot_handler *)&g_actor_behavior_retreat_overheat,
	/* 0x45 */ NULL,
	/* 0x46 */ &g_actor_behavior_rally_group.head,
	/* 0x47 */ &g_actor_behavior_joint_rally.base.head,
	/* 0x48 */ (s_slot_handler *)&g_actor_behavior_rally_range,
	/* 0x49 */ (s_slot_handler *)&g_actor_behavior_rally_attention,
	/* 0x4a */ (s_slot_handler *)&g_actor_behavior_retreat_rally,
	/* 0x4b */ NULL,
	/* 0x4c */ &g_actor_behavior_vehicle_enter.base.head,
	/* 0x4d */ (s_slot_handler *)&g_actor_behavior_player_vehicle,
	/* 0x4e */ (s_slot_handler *)&g_actor_behavior_vehicle_reentry,
	/* 0x4f */ (s_slot_handler *)&g_actor_behavior_vehicle_seek,
	/* 0x50 */ &g_actor_behavior_vehicle_board.head,
	/* 0x51 */ &g_actor_behavior_vehicle_combat.head,
	/* 0x52 */ &g_actor_behavior_vehicle_charging.head,
	/* 0x53 */ &g_actor_behavior_vehicle_ram.head,
	/* 0x54 */ &g_actor_behavior_vehicle_reposition.head,
	/* 0x55 */ (s_slot_handler *)&g_actor_behavior_cover_vehicle,
	/* 0x56 */ (s_slot_handler *)&g_actor_behavior_cover_rear,
	/* 0x57 */ (s_slot_handler *)&g_actor_behavior_cover_passenger,
	/* 0x58 */ &g_actor_behavior_driver_evasion.head,
	/* 0x59 */ &g_actor_behavior_vehicle_collect.head,
	/* 0x5a */ &g_actor_behavior_vehicle_halt.head,
	/* 0x5b */ (s_slot_handler *)&g_actor_behavior_vehicle_exit,
	/* 0x5c */ (s_slot_handler *)&g_actor_behavior_vehicle_escape,
	/* 0x5d */ &g_actor_behavior_vehicle_flip.base.head,
	/* 0x5e */ (s_slot_handler *)&g_actor_behavior_vehicle_crouch,
	/* 0x5f */ (s_slot_handler *)&g_actor_behavior_vehicle_patrol,
	/* 0x60 */ (s_slot_handler *)&g_actor_behavior_vehicle_area,
	/* 0x61 */ NULL,
	/* 0x62 */ &g_actor_behavior_postcombat.head,
	/* 0x63 */ &g_actor_behavior_postcombat_allies.head,
	/* 0x64 */ &g_actor_behavior_ally_body.head,
	/* 0x65 */ &g_actor_behavior_enemy_body.head,
	/* 0x66 */ &g_actor_behavior_regroup.head,
	/* 0x67 */ NULL,
	/* 0x68 */ &g_actor_behavior_default.head,
	/* 0x69 */ NULL,
	/* 0x6a */ &g_actor_behavior_standby.head,
	/* 0x6b */ &g_actor_behavior_squad_area.head,
	/* 0x6c */ &g_actor_behavior_point_circuit.head,
	/* 0x6d */ &g_actor_behavior_patrol.head,
	/* 0x6e */ (s_slot_handler *)&g_actor_behavior_never_trigger,
	/* 0x6f */ NULL,
	/* 0x70 */ &g_actor_behavior_group_pause.head,
	/* 0x71 */ NULL,
	/* 0x72 */ &g_actor_behavior_swarm_root.head,
	/* 0x73 */ &g_actor_behavior_swarm_attack.head,
	/* 0x74 */ &g_actor_behavior_swarm_hold_distance.head,
	/* 0x75 */ (s_slot_handler *)&g_actor_behavior_swarm_claim_body,
	/* 0x76 */ &g_actor_behavior_swarm_scatter.head,
	/* 0x77 */ &g_actor_behavior_release_creature.head,
	/* 0x78 */ &g_actor_behavior_group_assault.head,
	/* 0x79 */ &g_actor_behavior_taunt.head,
	/* 0x7a */ NULL,
	/* 0x7b */ (s_slot_handler *)&g_actor_behavior_choose_weapon,
	/* 0x7c */ &g_actor_behavior_vehicle_melee.head,
	/* 0x7d */ NULL,
	/* 0x7e */ &g_actor_behavior_formation.base.head,
	/* 0x7f */ &g_actor_behavior_provoke_ally.base.head,
	/* 0x80 */ &g_actor_behavior_impulse_reaction.head,
	/* 0x81 */ &g_actor_behavior_path_recovery.head,
	/* 0x82 */ &g_actor_behavior_deploy_weapon.head
};

// The stack and request queue occupy the same bytes in s_behavior_actor_view and s_actor_view.
#define ACTOR_BEHAVIOR_OWNER(actor_index) \
	((s_behavior_actor_view *)(g_actors->data + ((actor_index) & k_record_pool_index_mask) * sizeof(s_behavior_actor_view)))

/* Finds the level of the actor's stack at which a behavior should start. That is the level below the nearest required
   parent or command script, or level 1 if neither appears. A behavior that needs no parent goes below the given level.
   Returns NONE if the stack has no such level.
   The loop is written this way to match the original's code. */
// @retail 0x1a8080
short actor_behavior_get_insert_level(short type, s_behavior_actor_view *owner, short level)
{
	short result = NONE;
	short parent_type = g_actor_behavior_handler_table[type]->wanted_type;

	if (parent_type != NONE)
	{
		while (level >= 0)
		{
			short level_type = owner->slots[level].type;
			if (level_type == parent_type || level_type == _behavior_command_script)
				goto found;
			level--;
		}
		level = 0;
		goto done;
	found:
		if (level == NONE)
			level = 0;
	}
done:
	if (level < k_actor_behavior_depth - 1)
		result = level + 1;
	return result;
}

/* Starts a behavior at a level of the actor's stack (0 through 3) in place of what runs there and below.
   Returns true if it starts. The start callback runs before anything stops. A missing callback counts as success.
   On success it stops the old behaviors from the deepest level up through the requested one
   and copies the supplied state. Null state leaves the slot's child index and local variables alone.
   Failure can still change the supplied state. A level past 3 can report success and set deepest_slot_index
   without writing a slot. */
// @retail 0x1a80e0
bool actor_behavior_start_at_level(long actor_index, short type, s_slot *state, short level)
{
	s_behavior_actor_view *owner = ACTOR_BEHAVIOR_OWNER(actor_index);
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
		// Let each displaced behavior release its claims before reusing its slot.
		short i;
		for (i = owner->deepest_slot_index; i >= level; i--)
		{
			s_slot *slot = &owner->slots[i];
			t_slot_proc stop = g_actor_behavior_handler_table[slot->type]->stop;
			if (stop)
				stop(actor_index, i < k_actor_behavior_depth ? slot : 0);
			slot->type = NONE;
			slot->state = _slot_stopped;
		}

		// Install the new behavior. A group with supplied state starts with no child selected.
		owner->deepest_slot_index = level;
		if (level < k_actor_behavior_depth)
		{
			s_slot *slot = &owner->slots[level];
			if (slot)
			{
				if (state)
				{
					if (handler->kind == _slot_group)
						state->child_index = NONE;
					*slot = *state;
				}
				else
				{
					slot->type = type;
				}
				slot->state = _slot_running;
				slot->time = g_game_time_globals->game_time;
			}
		}
	}
	return started;
}

/* Asks a group to try an extra child for some ticks. Returns true if the request gets a place in the queue.
   The queue stores and compares queue_priority as a signed short. A full queue requires a value
   above its lowest priority. The group scores the child separately when it chooses. */
// @retail 0x1a8220
bool actor_behavior_queue_request(long actor_index, short type, short duration_ticks, long queue_priority,
	short group_type, short reference_type, short insertion_mode)
{
	short chosen = NONE;
	bool result = false;
	s_behavior_actor_view *owner = ACTOR_BEHAVIOR_OWNER(actor_index);
	short lowest_priority = (short)queue_priority;
	short i = 0;

	do
	{
		s_behavior_request *entry = &owner->behavior_requests[i];
		if (entry->type == NONE)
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
	while (i < (long)NUMBEROF(owner->behavior_requests));

	if (chosen != NONE)
	{
		s_behavior_request *entry = &owner->behavior_requests[chosen];
		entry->type = type;
		entry->remaining_ticks = duration_ticks;
		entry->group_type = group_type;
		entry->priority = (short)queue_priority;
		entry->reference_behavior_type = reference_type;
		entry->insertion_mode = insertion_mode;
		result = true;
	}
	return result;
}

// Runs the deepest behavior's tick callback if it has one.
// Only action handlers have the tick and control fields after the common header.
// @retail 0x1a82d0
void actor_behavior_current_tick(long actor_index)
{
	s_behavior_actor_view *owner = ACTOR_BEHAVIOR_OWNER(actor_index);
	s_slot *slot = &owner->slots[owner->deepest_slot_index];
	s_slot_action_handler *handler = (s_slot_action_handler *)g_actor_behavior_handler_table[slot->type];

	if (handler->head.kind == _slot_action && handler->on_behavior_tick)
		handler->on_behavior_tick(actor_index, slot);
}

// Lets the deepest action set the actor's controls if it has a control callback. Idle has none.
// @retail 0x1a8320
void actor_behavior_current_update_controls(long actor_index)
{
	s_behavior_actor_view *owner = ACTOR_BEHAVIOR_OWNER(actor_index);
	s_slot *slot = &owner->slots[owner->deepest_slot_index];
	s_slot_action_handler *handler = (s_slot_action_handler *)g_actor_behavior_handler_table[slot->type];

	if (handler->head.kind == _slot_action && handler->on_control_update)
		handler->on_control_update(actor_index, slot);
}

// Gives a child the lowest priority that can win a choice.
// @retail 0x1a8370
short __stdcall actor_behavior_priority_minimum(long)
{
	return k_actor_priority_minimum;
}

// Starts the default behavior in the same alert stance as combat and always returns true.
// @retail 0x1a8380
bool __stdcall actor_behavior_default_start(long actor_index, s_slot *)
{
	ACTOR_BEHAVIOR_OWNER(actor_index)->activity_mode = _activity_alert;
	return true;
}

s_slot_child g_actor_behavior_default_child_table[] =
{
	{_behavior_vehicle_patrol, 0, NONE, {0}, 0, 0, 0},
	{_behavior_vehicle_area, k_child_can_interrupt_flag, NONE, {0}, 0, 0, 0},
	// Hold position shares the player vehicle timer. Even with zero delay, at least one tick
	// must pass since either child last used the timer.
	{_behavior_hold_position, 0, _player_vehicle_timer, {0}, 0, 0, 0},
};

s_slot_group_handler g_actor_behavior_default =
{
	{
		_behavior_default, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_priority_minimum, actor_behavior_evaluate_continue,
		actor_behavior_default_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_choose_prioritized, (long)NUMBEROF(g_actor_behavior_default_child_table), g_actor_behavior_default_child_table
};

// Sets the controls of a retreat, including weaving, aim along the path and a crouch at rest.
// Without a destination the actor requests a hold. With one it requests a firing position goal
// only if it can update its path. Otherwise it makes no movement request.
// If the goal fails, the actor drops its claim and seeks a new position if path_exclusion_mask
// exceeds 4 or its team is hostile to the player's team. Bit i of the mask excludes saved link i of an
// earlier path. When the actor gets stuck on its path, the mask counts up by one and wraps from 32 to 0.
// A failed ground search turns 0 into 32.
// @retail 0x1b0110
void __stdcall actor_behavior_retreat_update_controls(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_retreat_slot_state *state = (s_retreat_slot_state *)slot;

	actor->aiming_mode = _actor_aim_to_fire;
	actor->aiming_direction_type = _actor_direction_path;
	actor->firing_override_flags[_ignore_firing_direction] = true;
	actor->animation_mode_flags[_actor_mode_request_retreat] = true;
	actor->should_crouch_at_rest = true;
	actor->unused_retreat_flag = true;
	actor->should_weave = true;
	s_reference reference = state->route.destination_reference;

	if (REFERENCE_EQUAL(reference, g_firing_position_none))
	{
		actor_hold_position(actor_index);
	}
	else if (actor->can_update_path)
	{
		if (actor_set_firing_position_goal(actor_index, _goal_firing_position, reference, NULL, false))
		{
			actor_claim_firing_position(actor_index, state->route.destination_reference);
			actor->can_reuse_firing_position = state->route.can_reuse_position;
		}
		else if (actor->path_exclusion_mask > k_retreat_path_exclusion_limit || team_is_enemy(actor->team, k_ai_player_team))
		{
			if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
			{
				actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
				actor_hold_position(actor_index);
				actor_claim_firing_position(actor_index, g_firing_position_none);
			}
			state->route.destination_reference = g_firing_position_none;
			state->route.needs_new_position = true;
		}
	}
}

// Returns the squared distance to the visit point, including the height difference.
static inline real actor_behavior_distance_squared3d(point3f const *from, point3f const *to)
{
	real dx = from->x - to->x;
	real dy = from->y - to->y;
	real dz = from->z - to->z;

	return dz * dz + dy * dy + dx * dx;
}

// Sets the actor's controls for a visit to a fallen ally. The actor requests a hold inside the visit radius.
// With a body reference it suppresses fire. It aims at its target until within two units of the visit point.
// There it marks arrival, aims and looks at the body and requests a crouch only at rest.
// @retail 0x1b3c60
void __stdcall actor_behavior_visit_ally_body_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_postcombat_slot_state *state = (s_postcombat_slot_state *)slot;
	s_path_node_position *destination = &state->visit.destination;
	real distance_squared;

	// Convert a point attached to an object to world coordinates, using its stored coordinates if conversion fails.
	// The two distance calculations sum the squares in different orders to match the original's code.
	if (destination->binding_index == NONE)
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

	// Request a hold within one unit of the saved visit point.
	if (state->visit.radius * state->visit.radius > distance_squared)
		actor_hold_position(actor_index);
	if (state->visit.prop_ref_index != NONE)
	{
		if (distance_squared < k_body_visit_distance_squared)
		{
			// Within two units, request the arrival line once per visit, even if the request fails.
			// The start callback can request a different line on the way here.
			if (!state->visit.has_requested_callout)
			{
				ai_dialogue_request_actor_line(_dialogue_visit_ally_body, actor_index, NULL,
					prop_node_get(state->visit.prop_ref_index)->object_index, NONE);
				state->visit.has_requested_callout = true;
			}
			// The wait can begin while the actor is still moving.
			state->visit.arrived = true;
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_prop;
			actor->aiming_target.prop_ref_index = state->visit.prop_ref_index;
			actor->looking_mode = _actor_look_requested;
			actor->looking_direction_type = _actor_direction_prop;
			actor->looking_target.prop_ref_index = state->visit.prop_ref_index;
			actor->unused_look_parameter = NONE;
			actor->should_crouch_at_rest = true;
			actor->should_crouch_while_moving = false;
			actor->wants_to_fire = false;
		}
		else
		{
			actor->aiming_mode = _actor_aim_requested;
			actor->aiming_direction_type = _actor_direction_target;
			actor->wants_to_fire = false;
		}
	}
}

bool __stdcall actor_behavior_point_circuit_move(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_wait_start(long actor_index, s_slot *slot);

// Starts the point circuit, in which a flying actor visits its candidate firing positions one after another.
// The circuit begins at the first point. Always returns true.
// The actor requests takeoff, but a failed request does not prevent the circuit from starting.
// @retail 0x1bcee0
bool __stdcall actor_behavior_point_circuit_start(long actor_index, s_slot *slot)
{
	s_unit_request request;

	memset(&request, 0, sizeof(request));
	long unit_index = actor_get(actor_index)->unit_index;
	request.type = _unit_request_takeoff;
	unit_request_dispatch(unit_index, &request);
	((s_counter_behavior_state *)slot)->counter = 0;
	actor_reset_state(actor_index);
	return true;
}

/* Moves the point circuit on to its next point when the actor reaches one. It never finishes by itself. */
// @retail 0x1bcf90
short __stdcall actor_behavior_point_circuit_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	if (actor_get(actor_index)->route_status == k_route_arrived)
	{
		s_counter_behavior_state *state = (s_counter_behavior_state *)slot;

		actor_reset_movement_goal(actor_index);
		state->counter++;
	}
	return g_actor_behavior_result_continue;
}

/* Makes the actor aim along the world's forward axis during the point circuit. */
// @retail 0x1bd1e0
void __stdcall actor_behavior_point_circuit_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = _actor_aim_to_fire;
	actor->aiming_direction_type = _actor_direction_vector;
	actor->aiming_target.vector = *g_real_math_forward3d;
}

/* Counts down the wait. Returns NONE when it expires, or the continue result while ticks remain. */
// @retail 0x1bd330
short __stdcall actor_behavior_wait_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_counter_behavior_state *state = (s_counter_behavior_state *)slot;
	short result = g_actor_behavior_result_continue;

	if (--state->counter <= 0)
		result = g_actor_behavior_result_none;
	return result;
}

/* Chooses what the actor does while it waits. It requests a hold and aims at its target if it has one.
   Returns the type of the child with the best priority, the continue result to keep the current child,
   or NONE to end the wait. */
// @retail 0x1bd350
short __stdcall actor_behavior_wait_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = actor_behavior_choose_prioritized(actor_index, level, candidate_slot);

	actor_hold_position(actor_index);
	if (actor->current_target_prop_ref_index != NONE)
	{
		actor->aiming_mode = _actor_aim_to_fire;
		actor->aiming_direction_type = _actor_direction_target;
	}
	return result;
}

s_slot_action_handler g_actor_behavior_point_circuit =
{
	{
		_behavior_point_circuit, _slot_action, NONE, k_initial_decision_stamp, 0,
		actor_behavior_priority_high, actor_behavior_point_circuit_evaluate,
		actor_behavior_point_circuit_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_point_circuit_move, 0, actor_behavior_point_circuit_control
};

s_slot_child g_actor_behavior_wait_child_table[] =
{
	{_behavior_at_rest, 0, NONE, {0}, 0.0f, 0, 0},
};

s_slot_group_handler g_actor_behavior_wait =
{
	{
		_behavior_wait, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_priority_high, actor_behavior_wait_evaluate,
		actor_behavior_wait_start, slot_proc_nothing, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_wait_choose, 1, g_actor_behavior_wait_child_table
};

/* Starts a wait of random length and returns true if the actor waits. actor_update_alert_state requests
   the wait when an actor is suddenly alarmed. A recent hit, a missing character range or a
   nonpositive upper bound prevents waiting. The draw must round to at least one tick before aimed
   fire or a point-blank threat halves the count, so a wait can start with zero ticks.
   An enemy seen at point-blank range halves the count even if it has not fired. */
// @retail 0x1bd230
bool __stdcall actor_behavior_wait_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_counter_behavior_state *state = (s_counter_behavior_state *)slot;

	if (actor->threat_level < _threat_recent_hit)
	{
		// The character accessor returns the selected pair of times as an untyped pointer.
		s_character_wait_range *range = (s_character_wait_range *)actor_get_character_wait_range(actor_index);

		if (range && range->upper > 0.0f)
		{
			state->counter = (short)real_to_long(random_real_between(
				&g_random_seeds->deterministic_seed, __FILE__, __LINE__, range->lower, range->upper) *
				g_game_time_globals->ticks_per_second);
			if (state->counter > 0)
			{
				if (actor->threat_level >= _threat_aimed_fire)
					state->counter /= 2;
				result = true;
			}
		}
	}

	return result;
}

/* Clears movement settings but preserves the destination and goal sector. */
PRIVATE __forceinline void actor_move_command_clear(s_actor_movement_goal *command)
{
	command->goal_type = _goal_none;
	command->can_pass_through = false;
	command->pass_through_speed = 0.0f;
	command->speed_scale = 0.0f;
	command->arrival_radius_override = 0.0f;
	command->prop_radius = 0.0f;
	command->has_pass_direction = false;
	command->has_facing_override = false;
	command->target_object_index = NONE;
	command->is_cover_goal = false;
}

/* Sends a flying actor to the point, reusing a point goal within 0.1 units if it names no sector of walkable ground.
   A nonflying actor loses its movement goal, path and saved link exclusions. */
PRIVATE __forceinline void actor_fly_toward_point(long actor_index, s_path_node_position const *destination)
{
	s_actor_view *actor = actor_get(actor_index);
	if (!actor->is_flying)
		actor_reset_movement_goal(actor_index);
	else
	{
		actor_claim_firing_position(actor_index, g_firing_position_none);
		if (actor->goal_type == _goal_point && actor->goal_sector_index == NONE &&
			!(path_point_distance_squared(destination, &actor->goal_target) > k_flight_goal_tolerance * k_flight_goal_tolerance))
		{
			if (actor->can_update_path && !actor->has_attempted_path_search)
				actor_plan_path(actor_index, 0);
		}
		else
		{
			actor_reset_movement_goal(actor_index);
			// The movement goal starts at goal_type in the actor record.
			actor_move_command_clear((s_actor_movement_goal *)&actor->goal_type);
			actor->goal_target = *destination;
			actor->goal_type = _goal_point;
			actor->can_pass_through = true;
			actor->goal_sector_index = NONE;
			actor->target_object_index = NONE;
			if (actor->is_flying)
				actor->flight_steering_mode = _flight_steering_reset;
			actor_plan_path(actor_index, 0);
		}
	}
}

// Guides a flying actor around candidate firing positions and always returns true.
// The actor skips point selection while following a valid path.
// An index past the last point restarts the circuit. No candidates leave the goal
// unchanged. Choosing a point clears a nonflying actor's goal.
// @retail 0x1bcfd0
bool __stdcall actor_behavior_point_circuit_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (!actor->has_valid_path || actor->route_status != k_route_following)
	{
		s_firing_position_request request;
		s_firing_position_candidate_view points[k_maximum_firing_position_candidates];
		memset(&request, 0, sizeof(request));
		request.uses_flight_paths = true;
		short point_count = firing_position_collect_candidates(actor_index, points, (long)NUMBEROF(points), &request);
		if (point_count > 0)
		{
			s_counter_behavior_state *state = (s_counter_behavior_state *)slot;
			if (state->counter >= point_count)
				state->counter = 0;
			point3f position;
			s_path_node_position destination;
			path_point_get_world_position(points[state->counter].path_position, &position);
			destination.point = position;
			destination.binding_index = NONE;
			actor_fly_toward_point(actor_index, &destination);
		}
	}
	return true;
}

// Aims along the seat's entry direction while the boarding approach supplies one.
// With no saved direction the actor's aim is left alone.
// @retail 0x1c0230
void __stdcall actor_behavior_vehicle_board_control(long actor_index, s_slot *slot)
{
	s_vehicle_board_slot_state *state = (s_vehicle_board_slot_state *)slot;

	if (state->boarding.has_aim_direction)
	{
		s_actor_view *actor = actor_get(actor_index);

		actor->aiming_mode = _actor_aim_to_fire;
		actor->aiming_direction_type = _actor_direction_vector;
		actor->aiming_target.point = state->boarding.aim_direction;
	}
}

/* Tells the running weapon deployment, if any, which weapon object the actor has just placed.
   Always clears the actor's flag for a weapon it can deploy. */
// @retail 0x1c1540
void actor_behavior_record_deployed_weapon(long actor_index, long deployed_weapon_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long level = actor_behavior_find_level(actor_index, _behavior_deploy_weapon);

	if (level != NONE)
	{
		((s_deploy_weapon_slot_state *)&actor->slots[level])->deployment.deployed_weapon_index = deployed_weapon_index;
	}
	actor->has_deployable_weapon = false;
}

// Gives the close approach high priority when it is enabled for the actor, otherwise none.
// The behavior brings the actor close to its target. Beyond 5 units the actor moves
// toward the target. Within 1.75 units it looks for a firing position away from enemies.
// A squad order or a script enables it.
// In the PC version the actor also needs a target. The console can give the behavior high priority without one.
// If it runs without a target, the callbacks below can read a missing target.
// @retail 0x1c1590
short __stdcall actor_behavior_close_approach_priority(long actor_index)
{
	PORT_RETURN_IF(actor_get(actor_index)->current_target_prop_ref_index == NONE, k_actor_priority_none);
	short result = k_actor_priority_none;

	if (actor_get(actor_index)->is_close_approach_enabled)
	{
		result = k_actor_priority_high;
	}
	return result;
}

// Starts the close approach and always returns true. Clears the goal and path,
// saves the target and refreshes scores with the smaller current-target bonus.
// actor_score_target awards this bonus only at alert state 5 or higher for a target whose body is not depleted.
// @retail 0x1c15c0
bool __stdcall actor_behavior_close_approach_start(long actor_index, s_slot *slot)
{
	s_close_approach_slot_state *state = (s_close_approach_slot_state *)slot;
	s_actor_view *actor = actor_get(actor_index);

	actor_reset_state(actor_index);
	state->has_searched_for_position = false;
	state->prop_ref_index = actor->current_target_prop_ref_index;
	actor->reduces_target_bonus = true;
	actor_refresh_target_scores(actor_index);
	return true;
}

// Ends the close approach. Restores the usual current-target bonus for future scoring. Leaves existing scores alone.
// @retail 0x1c1640
void __stdcall actor_behavior_close_approach_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->reduces_target_bonus = false;
}

// Decides whether the close approach goes on. It ends if it is disabled or, in the PC version, the target is lost.
// A new target or a distance over 3.75 units after a search clears the goal and restarts the approach.
// Before the first search, the actor drops its goal below 2.5 units.
// @retail 0x1c1670
short __stdcall actor_behavior_close_approach_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	PORT_RETURN_IF(actor_get(actor_index)->current_target_prop_ref_index == NONE, g_actor_behavior_result_none);
	s_close_approach_slot_state *state = (s_close_approach_slot_state *)slot;
	short result = g_actor_behavior_result_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *prop_ref;

	if (!actor->is_close_approach_enabled)
	{
		result = g_actor_behavior_result_none;
	}
	else
	{
		prop_ref = prop_node_get(actor->current_target_prop_ref_index);
		if (actor->current_target_prop_ref_index != state->prop_ref_index)
		{
			state->prop_ref_index = actor->current_target_prop_ref_index;
			state->has_searched_for_position = false;
			state->settled = false;
			actor_reset_movement_goal(actor_index);
		}
		if (state->has_searched_for_position)
		{
			if (prop_ref->distance > k_resume_approach_distance)
			{
				actor_reset_movement_goal(actor_index);
				state->has_searched_for_position = false;
				state->settled = false;
			}
		}
		else if (k_approach_radius > prop_ref->distance)
		{
			actor_reset_movement_goal(actor_index);
		}
	}
	return result;
}

// Returns the current prop reference and advances the caller's index to the next one.
// At the end of the list, returns NULL and leaves the index at NONE.
static inline s_prop_node_view *actor_behavior_prop_next(long *prop_ref_index)
{
	s_prop_node_view *prop_ref = NULL;

	if (*prop_ref_index != NONE)
	{
		prop_ref = prop_node_get(*prop_ref_index);
		*prop_ref_index = prop_ref->next_index;
	}
	return prop_ref;
}

// Chooses a close approach goal and always returns true. A new goal requires permission to update
// the path and, in the PC version, a target. Beyond 5 units the actor tries to approach directly.
// Below 1.75 units it searches for a firing position. Between those distances this callback leaves the
// goal alone until the first search. A previous search allows another out to 5 units, but evaluation
// clears has_searched_for_position above 3.75.
// @retail 0x1c1730
bool __stdcall actor_behavior_close_approach_move(long actor_index, s_slot *slot)
{
	PORT_RETURN_IF(actor_get(actor_index)->current_target_prop_ref_index == NONE, true);
	s_close_approach_slot_state *state = (s_close_approach_slot_state *)slot;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->can_update_path)
	{
		s_prop_node_view *prop_ref = prop_node_get(actor->current_target_prop_ref_index);

		if (prop_ref->distance > k_approach_distance)
		{
			// Only an accepted goal gets the 2.5-unit arrival radius.
			if (actor_set_prop_goal(actor_index, actor->current_target_prop_ref_index, 0.0f, false))
			{
				actor->arrival_radius_override = k_approach_radius;
			}
		}
		else if (state->has_searched_for_position || k_reposition_distance > prop_ref->distance)
		{
			byte *buffer = ai_scratch_buffer_get();
			s_firing_position_search search;
			long prop_ref_index;
			long displaced_actor_index;
			bool has_valid_search_path;
			s_firing_position_candidate_view candidate;
			s_reference reference;

			memset(&search, 0, sizeof(search));
			search.type = _firing_position_search_combat;
			s_prop_node_view *other_ref;

			// Positions farther from the nearest enemy score better, up to the sphere radius.
			// The search has room for 32 spheres.
			prop_ref_index = actor_get(actor_index)->first_prop_ref_index;
			while ((other_ref = actor_behavior_prop_next(&prop_ref_index)) != NULL &&
				search.sphere_count < (long)NUMBEROF(search.spheres))
			{
				if (other_ref->type == _prop_enemy)
				{
					s_prop_observation_view *observation = prop_node_observation(other_ref);

					search.spheres[search.sphere_count].center = observation->position;
					search.spheres[search.sphere_count].radius = k_enemy_distance_bonus_radius;
					search.sphere_count++;
				}
			}

			// A successful search supplies the firing position and any path already found.
			reference = firing_position_search_with_fallback(&search, actor_index, &candidate,
				&displaced_actor_index, buffer, &has_valid_search_path);
			if (!REFERENCE_EQUAL(reference, g_firing_position_none))
			{
				actor_adopt_firing_position(actor_index, reference, displaced_actor_index, buffer, has_valid_search_path, true);
			}
			// The first search switches the distance test even if it finds no position.
			state->has_searched_for_position = true;
			ai_scratch_buffer_release(buffer);
		}
	}
	return true;
}

/* Sets the controls of the close approach. The actor aims at the target and requests a crouch at rest. In the PC
   version a missing target skips all controls.
   Until settled, the actor uses half throttle at any distance and requests a moving crouch below 2.5 units.
   It can settle below 1.25 units on the search tick itself and stays settled until evaluation resets the flag. */
// @retail 0x1c18f0
void __stdcall actor_behavior_close_approach_control(long actor_index, s_slot *slot)
{
	PORT_LEAVE_IF(actor_get(actor_index)->current_target_prop_ref_index == NONE);
	s_close_approach_slot_state *state = (s_close_approach_slot_state *)slot;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *prop_ref = prop_node_get(actor->current_target_prop_ref_index);

	actor->aiming_mode = _actor_aim_to_fire;
	actor->aiming_direction_type = _actor_direction_target;
	if (!state->settled && (!state->has_searched_for_position || !(k_settle_distance > prop_ref->distance)))
	{
		if (k_approach_radius > prop_ref->distance)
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

/* Clears the slot's prop reference when the actor loses that reference. Body visits, the close approach
   and other behaviors share this callback because they store the reference index right after the slot header. */
// @retail 0x1c1990
void __stdcall actor_behavior_release_prop(long actor_index, s_slot *slot, long prop_ref_index)
{
	s_close_approach_slot_state *state = (s_close_approach_slot_state *)slot;

	if (state->prop_ref_index == prop_ref_index)
	{
		state->prop_ref_index = NONE;
	}
}

s_slot_action_handler g_actor_behavior_close_approach =
{
	{
		_behavior_close_approach, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_close_approach_priority, actor_behavior_close_approach_evaluate,
		actor_behavior_close_approach_start, actor_behavior_close_approach_stop, NONE, {0},
		0, actor_behavior_release_prop, 0, 0, 0, 0, 0
	},
	actor_behavior_close_approach_move, slot_proc_nothing, actor_behavior_close_approach_control
};
