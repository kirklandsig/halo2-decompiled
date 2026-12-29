// @flags /O2 /arch:SSE /Gr
// After a fight, actors can visit an enemy body before checking on fallen allies or regrouping.
// This takes two phases, each a behavior group with its own children. In the first, _behavior_after_combat,
// the actor visits an enemy body or holds position. After ten to fifteen seconds it can enter the allies phase,
// _behavior_after_combat_allies, where it visits a fallen ally, regroups or holds position.
// The file also has a second subject, the inspect and grenade probe triggers. Only the joint search in
// actor_behavior_joint_search.cpp lists them as children.
// The regroup move and grenade probe follow the handler tables.
// A clump is a group of nearby teammates. A prop reference links an actor to a known object.
// The actor can use its own observation or one shared with other actors.
// This file reads the reference as a node in the actor's list or as the full s_prop_ref.
// Start at g_actor_behavior_postcombat_child_table and g_actor_behavior_postcombat_allies_child_table for the
// children of each phase. actor_behavior_postcombat_choose_initial chooses in the first phase and calls
// actor_behavior_postcombat_choose, which the allies phase uses directly.

#include "base_definitions.h"
#include "actor_datum.h"
#include "slot_handler.h"
#include "data_array.h"
#include "object_datum.h"
#include "ai_dialogue_requests.h"
#include "actor_movement_goals.h"
#include "actor_path_settings.h"
#include "props.h"
#include "actor_shared_records.h"
#include "actor_path_movement.h"
#include <string.h>
#include "actor_behavior_postcombat.h"
#include "path_node_bindings.h"
#include "actor_behavior.h"
#include "actor_behavior_deploy_weapon.h"
#include "random_fraction.h"
#include "actor_threat_assessment.h"
#include "character_tag_accessors.h"
#include "path.h"
#include "ai_path_locations.h"
#include "ai_visibility_probes.h"
#include "ai_clumps.h"
#include "actor_behavior_command_script.h"
#include "actor_grenade_preparation.h"
#include "ai.h"
#include "unit_animation_control.h"

enum
{
	k_body_claimed_flag = 1, // Set when a visit starts. This file leaves it set even if the approach fails.
	k_body_visit_initial_value = 2, // Both visits write unused_visit_value. Its purpose is unknown.
	k_postcombat_callout_seconds = 8,
	k_postcombat_states = 0x1c0f, // Alert states 0 through 3 in any movement mode.
	k_inspect_states = 0x7fc, // Alert states 2 through 9 on foot.
	_dialogue_grenade_probe = 0x21,
	_dialogue_light_losses = 0x5d,
	_dialogue_heavy_losses = 0x5e,
	_dialogue_moderate_losses = 0x5f,
	_dialogue_enemy_body = 0x60,
	_dialogue_postcombat = 0x61,
	_dialogue_ally_body = 0x62,
	_dialogue_regroup = 0x63
};

#define k_body_approach_seconds 15.0f
#define k_body_wait_seconds 4.0f
#define k_body_arrival_radius 1.0f
#define k_ally_body_radius 1.0f
#define k_enemy_body_radius 1.5f
#define k_enemy_body_fire_distance_squared 2.25f
#define k_ally_body_search_distance 3.5f
#define k_postcombat_minimum_seconds 10.0f
#define k_postcombat_maximum_seconds 15.0f
#define k_regroup_search_distance 10.0f
#define k_regroup_initial_distance 50.0f
#define k_regroup_arrival_radius 1.5f

struct s_regroup_slot
{
	s_slot_header header;
	bool is_search_complete;
	byte unknown0d[3];
	long partner_index;
	byte unknown14[sizeof(s_slot) - 0x14];
};
CHECK_SIZE(s_regroup_slot, sizeof(s_slot));

// Controls where the actor looks and when it fires during an enemy body visit.
// This declaration keeps the original symbol even though the definition uses a volatile pointer.
void __stdcall actor_behavior_enemy_body_control(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_regroup_move(long actor_index, s_slot *slot);
short __stdcall actor_behavior_grenade_probe_trigger(long actor_index, s_slot *slot);

// Requests a callout if the actor has a unit to speak it.
inline void actor_request_unit_vocalization(long actor_index, short callout_type)
{
	long unit_index = actor_get(actor_index)->unit_index;

	if (unit_index != NONE)
		vocalization_request(callout_type, unit_index, NONE, NONE, NONE, NULL);
}

// Returns whether the body visit continues or ends. Losing the body reference ends the visit at once.
// Count down the approach timeout until the route ends in arrival or the visit marks arrival.
// Then count down the wait. An ally visit can mark arrival while the actor is still moving.
// The visit ends when either timer expires.
// @retail 0x1b3590
short __stdcall actor_behavior_body_visit_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_postcombat_slot_state *state = (s_postcombat_slot_state *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->visit.prop_ref_index == NONE)
	{
		result = g_actor_behavior_result_none;
	}
	else if ((state->visit.has_move_goal && actor_get(actor_index)->route_status == k_route_arrived) || state->visit.arrived)
	{
		if (--state->visit.wait_ticks <= 0)
			result = g_actor_behavior_result_none;
	}
	else if (--state->visit.timeout_ticks <= 0)
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Updates the goal for the body visit and returns true if the goal is set or no update is due.
// When the actor needs a new goal, an unknown path sector or a failed move request gives false.
// @retail 0x1b3600
bool __stdcall actor_behavior_body_visit_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_postcombat_slot_state *state = (s_postcombat_slot_state *)slot_state_get(slot);
	bool result = true;

	if (actor->can_update_path && !state->visit.has_move_goal)
	{
		if (state->visit.sector_index != NONE)
			result = actor_set_point_goal(actor_index, &state->visit.destination, state->visit.sector_index, NONE, false);
		else
			result = false;
		if (result)
		{
			actor->arrival_radius_override = k_body_arrival_radius;
			state->visit.has_move_goal = true;
		}
	}
	return result;
}

// Gives an enemy body visit high priority if the current target is an unclaimed enemy body.
// @retail 0x1b3670
short __stdcall actor_behavior_enemy_body_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

		if (node->type == _prop_enemy_body && !(object_get(node->object_index)->ai_flags & k_body_claimed_flag))
			result = k_actor_priority_high;
	}
	return result;
}

// Claims the enemy body, starts the visit and always returns true.
// The caller must have an enemy body as the actor's current target.
// The actor has fifteen seconds to reach the body and four to stay.
// Both kinds of body visit set unused_visit_value to 2. No callback reads it, so its purpose is unknown.
// @retail 0x1b36e0
bool __stdcall actor_behavior_enemy_body_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_body_visit_state *state = &((s_postcombat_slot_state *)slot)->visit;
	s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
	s_prop_observation_view *body_state = prop_node_observation(node);
	byte *claim_flags = &object_get(node->object_index)->ai_flags;
	*claim_flags |= (long)k_body_claimed_flag;
	memset(state, 0, sizeof(*state));
	state->timeout_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_body_approach_seconds);
	state->wait_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_body_wait_seconds);
	state->prop_ref_index = actor->current_target_prop_ref_index;
	state->radius = k_enemy_body_radius;
	prop_update_path_location(actor->current_target_prop_ref_index);
	state->unused_visit_value = k_body_visit_initial_value;
	state->destination = body_state->path_position;
	long body_sector_index = body_state->sector_index;
	state->sector_index = body_sector_index;
	state->has_requested_callout = false;
	state->has_move_goal = false;
	return true;
}

// Checks the visit timers and restores the enemy body as the current target while the visit continues.
// @retail 0x1b3820
short __stdcall actor_behavior_enemy_body_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = actor_behavior_body_visit_evaluate(actor_index, slot, candidate_slot_byte);

	if (result == g_actor_behavior_result_continue)
	{
		s_postcombat_slot_state *state = (s_postcombat_slot_state *)slot;

		if (actor_get(actor_index)->current_target_prop_ref_index != state->visit.prop_ref_index && state->visit.prop_ref_index != NONE)
			actor_change_combat_focus(state->visit.prop_ref_index, actor_index);
	}
	return result;
}

// Keeps the actor looking at the body. Within 1.5 units it requests a raised weapon and gunfire each
// update, but requests the callout only once.
// The slot parameter is volatile to match the original's code.
// @retail 0x1b3880
void __stdcall actor_behavior_enemy_body_control(long actor_index, s_slot *volatile slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = (s_prop_node_view *)datum_get_inlined(g_prop_references, actor->current_target_prop_ref_index);
		s_path_node_position *target = &((s_postcombat_slot_state *)slot)->visit.destination;
		real distance_squared;

		if (target->binding_index == NONE)
		{
			vector3f offset;

			vector3d_from_points3d(&target->point, &actor->position, &offset);
			distance_squared = (offset.k * offset.k + offset.i * offset.i) + offset.j * offset.j;
		}
		else
		{
			point3f point;
			vector3f offset;

			path_point_get_world_position(target, &point);
			vector3d_from_points3d(&point, &actor->position, &offset);
			distance_squared = (offset.j * offset.j + offset.k * offset.k) + offset.i * offset.i;
		}
		actor->aiming_mode = _actor_aim_while_moving;
		actor->aiming_direction_type = _actor_direction_target;
		actor->looking_mode = _actor_look_requested;
		actor->looking_direction_type = _actor_direction_target;
		actor->unused_look_parameter = NONE;
		if (distance_squared < k_enemy_body_fire_distance_squared)
		{
			s_postcombat_slot_state *state;

			actor->wants_to_fire = true;
			actor->wants_weapon_raised = true;
			state = (s_postcombat_slot_state *)slot;
			if (!state->visit.has_requested_callout && node)
			{
				ai_dialogue_request_actor_line(_dialogue_enemy_body, actor_index, NULL, node->object_index, NONE);
				state->visit.has_requested_callout = true;
			}
		}
	}
}

// Gives an ally body visit high priority if a nearby fallen ally is unclaimed
// and the actor has its own observation of the body or a shared one.
// @retail 0x1b39e0
short __stdcall actor_behavior_ally_body_priority(long actor_index)
{
	long result = k_actor_priority_none;
	// Keep both pool addresses across the walk for the original compiler.
	s_record_pool *object_pool = g_object_headers;
	s_record_pool *node_pool = g_prop_references;

	long prop_ref_index = actor_get(actor_index)->first_prop_ref_index;

	while (prop_ref_index != NONE)
	{
		s_prop_node_view *node = (s_prop_node_view *)(node_pool->data +
			(prop_ref_index & k_record_pool_index_mask) * sizeof(s_prop_node_view));

		prop_ref_index = node->next_index;
		if (node->type != _prop_ally_body)
			continue;
		if (!(node->distance < k_ally_body_search_distance))
			continue;
		if (prop_node_observation(node)->sample_ticks == NONE)
			continue;
		if (((s_object_header_datum *)object_pool->data)
			[node->object_index & k_record_pool_index_mask].object->ai_flags & k_body_claimed_flag)
			continue;
		result = k_actor_priority_high;
		break;
	}
	return (short)result;
}

// Returns true if the actor finds and claims the first eligible fallen ally.
// Request a line now if the actor has a unit. Leave has_requested_callout clear because
// actor_behavior_visit_ally_body_control can request a different line on arrival.
// @retail 0x1b3a80
bool __stdcall actor_behavior_ally_body_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_body_visit_state *state = &((s_postcombat_slot_state *)slot)->visit;
	long next_prop_ref_index = actor_get(actor_index)->first_prop_ref_index;
	long body_prop_ref_index = NONE;

	while (next_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(next_prop_ref_index);
		long candidate_ref_index = next_prop_ref_index;

		next_prop_ref_index = node->next_index;
		if (node->type != _prop_ally_body)
			continue;
		if (!(node->distance < k_ally_body_search_distance))
			continue;
		if (prop_node_observation(node)->sample_ticks == NONE)
			continue;
		if (object_get(node->object_index)->ai_flags & k_body_claimed_flag)
			continue;
		body_prop_ref_index = candidate_ref_index;
		break;
	}
	if (body_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(body_prop_ref_index);
		s_prop_observation_view *body_state = prop_node_observation(node);
		byte *claim_flags = &object_get(node->object_index)->ai_flags;
		*claim_flags |= (long)k_body_claimed_flag;
		memset(state, 0, sizeof(*state));
		state->timeout_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_body_approach_seconds);
		state->wait_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_body_wait_seconds);
		state->prop_ref_index = body_prop_ref_index;
		state->radius = k_ally_body_radius;
		prop_update_path_location(body_prop_ref_index);
		state->unused_visit_value = k_body_visit_initial_value;
		state->destination = body_state->path_position;
		state->sector_index = body_state->sector_index;
		state->has_requested_callout = false;
		state->has_move_goal = false;
		long speaker_index = actor_get(actor_index)->unit_index;
		if (speaker_index != NONE)
			vocalization_request(_dialogue_ally_body, speaker_index, node->object_index, NONE, NONE, NULL);
		result = true;
	}
	return result;
}

// Chooses a child behavior by priority in either phase. Once the actor's group (clump) leaves postcombat,
// ends the phase if no child is chosen or the actor was holding position. A visit or regroup already
// under way can still finish. The hold position test reads the child slot before the new choice takes effect.
// @retail 0x1b3e20
short __stdcall actor_behavior_postcombat_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = actor_behavior_choose_prioritized(actor_index, level, candidate_slot);

	if (actor->clump_index != NONE && clump_get_by_index(actor->clump_index)->state != _clump_postcombat &&
		(actor->slots[level].child_index == NONE || actor->slots[level + 1].type == _behavior_hold_position))
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Gives regrouping high priority for a clump member that has neither started regrouping nor been chosen by a partner.
// @retail 0x1b3ea0
short __stdcall actor_behavior_regroup_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->clump_index != NONE && !actor->postcombat_regroup_flags.has_started_regrouping &&
		!actor->postcombat_regroup_flags.was_chosen_for_regrouping)
		result = k_actor_priority_high;
	return result;
}

// Starts regrouping and always returns true. Clears the chosen partner, resets movement and
// marks the actor as looking for a clump member. The move callback searches for the partner.
// @retail 0x1b3ee0
bool __stdcall actor_behavior_regroup_start(long actor_index, s_slot *slot)
{
	s_regroup_slot *state = (s_regroup_slot *)slot;
	s_actor_view *actor = actor_get(actor_index);

	state->is_search_complete = false;
	state->partner_index = NONE;
	actor_reset_state(actor_index);
	actor->postcombat_regroup_flags.has_started_regrouping = true;
	return true;
}

// Ends regrouping on arrival and greets the partner if present. It also ends if the search is
// marked complete without a partner. No regroup callback here sets that flag, so the actor
// can search again on each path update.
// @retail 0x1b3f60
short __stdcall actor_behavior_regroup_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_regroup_slot *state = (s_regroup_slot *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->is_search_complete && state->partner_index == NONE)
		return g_actor_behavior_result_none;
	if (actor_get(actor_index)->route_status == k_route_arrived)
	{
		if (state->partner_index != NONE)
			ai_dialogue_request_actor_line(_dialogue_regroup, actor_index, NULL,
				actor_get(state->partner_index)->unit_index, NONE);
		return g_actor_behavior_result_none;
	}
	return result;
}

// Starts the first postcombat phase and always returns true. Requests a callout and clears the
// flags that record regrouping.
// After ten to fifteen seconds, the actor can enter the allies phase when it is holding position.
// @retail 0x1b4240
bool __stdcall actor_behavior_postcombat_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_body_visit_state *state = &((s_postcombat_slot_state *)slot)->visit;
	real seconds = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
		k_postcombat_minimum_seconds, k_postcombat_maximum_seconds);

	actor_request_unit_vocalization(actor_index, _dialogue_postcombat);
	state->wait_ticks = 0;
	state->has_requested_callout = false;
	state->prop_ref_index = actor->current_target_prop_ref_index;
	state->can_regroup = false;
	state->timeout_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * seconds);
	memset(&actor->postcombat_regroup_flags, 0, sizeof(actor->postcombat_regroup_flags));
	return true;
}

// Returns the allies phase once the actor is free to regroup, or continue while it waits.
// @retail 0x1b4310
short __stdcall actor_behavior_postcombat_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_postcombat_slot_state *state = (s_postcombat_slot_state *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->visit.can_regroup)
		result = _behavior_after_combat_allies;
	return result;
}

// Gives postcombat high priority when the actor has reached its firing position and the clump is in postcombat.
// @retail 0x1b4330
short __stdcall actor_behavior_postcombat_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_index != NONE && actor->has_reached_firing_position &&
		clump_get_by_index(actor->clump_index)->state == _clump_postcombat)
		result = k_actor_priority_high;
	return result;
}

// Clearing the actor's level locations resets the sector in the phase's own slot.
// Neither phase stores a destination there. A body visit keeps its sector in a separate slot.
// @retail 0x1b4480
void __stdcall actor_behavior_postcombat_reset(long actor_index, s_slot *slot)
{
	s_postcombat_slot_state *state = (s_postcombat_slot_state *)slot;

	state->visit.sector_index = NONE;
}

// Chooses between visiting an enemy body and holding position, and requests a casualty callout after eight seconds.
// In this slot wait_ticks counts up throughout the phase. A body visit counts the same field down instead.
// Once the timeout expires, the actor can enter the allies phase when it is holding position.
// The volatile accesses match the original's code.
// @retail 0x1b4390
short __stdcall actor_behavior_postcombat_choose_initial(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_postcombat_slot_state *state = (s_postcombat_slot_state *)&actor->slots[level];
	state->visit.wait_ticks++;
	state->visit.timeout_ticks--;
	short result = actor_behavior_postcombat_choose(actor_index, level, candidate_slot);
	if (state->visit.timeout_ticks <= 0)
	{
		*(volatile short *)&state->visit.timeout_ticks = 0;
		if (((volatile s_postcombat_slot_state *)state)->header.child_index != NONE &&
			actor->slots[level + 1].type == _behavior_hold_position)
			state->visit.can_regroup = true;
	}
	if (state->visit.wait_ticks >= g_game_time_globals->ticks_per_second * k_postcombat_callout_seconds &&
		!state->visit.has_requested_callout && actor->clump_index != NONE)
	{
		/* Light losses are below a fifth of the clump's side, heavy four fifths or more, moderate between. */
		short callout_type;
		switch ((short)clump_classify_side_losses(actor->clump_index))
		{
		case _clump_moderate_losses:
			callout_type = _dialogue_moderate_losses;
			break;
		case _clump_light_losses:
			callout_type = _dialogue_light_losses;
			break;
		case _clump_heavy_losses:
			callout_type = _dialogue_heavy_losses;
			break;
		}
		ai_dialogue_request_actor_line(callout_type, actor_index, NULL, NONE, NONE);
		state->visit.has_requested_callout = true;
	}
	return result;
}

// Starts the allies phase and always returns true. Saves the current target and clears the group's own timer
// and flags. No callback of this phase reads that timer or those flags. A visit or regroup keeps its state
// in its own slot.
// @retail 0x1b4490
bool __stdcall actor_behavior_postcombat_allies_start(long actor_index, s_slot *slot)
{
	s_postcombat_slot_state *state = (s_postcombat_slot_state *)slot;
	s_actor_view *actor = actor_get(actor_index);

	state->visit.wait_ticks = 0;
	state->visit.has_requested_callout = false;
	state->visit.prop_ref_index = actor->current_target_prop_ref_index;
	state->visit.can_regroup = false;
	return true;
}

// Selects the inspect behavior when the character has search settings and the actor has a tracked target.
// @retail 0x1b44d0
short __stdcall actor_behavior_inspect_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor_get_character_search_settings(actor_index) && actor->current_target_prop_ref_index != NONE &&
		prop_node_view(prop_node_get(actor->current_target_prop_ref_index)))
		result = _behavior_inspect;
	return result;
}

long g_actor_behavior_enemy_body_mask = k_alert_on_foot_mask;

s_slot_action_handler g_actor_behavior_enemy_body =
{
	{
		_behavior_enemy_body, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_enemy_body_priority, actor_behavior_enemy_body_evaluate, actor_behavior_enemy_body_start, 0, NONE, {0},
		0, actor_behavior_release_prop, 0, 0, 0, 0, 0
	},
	actor_behavior_body_visit_move, 0, actor_behavior_enemy_body_control
};
static c_slot_mask_initializer actor_enemy_body_initialize_mask(
	g_actor_behavior_enemy_body.head.mask, g_actor_behavior_enemy_body_mask);

long g_actor_behavior_ally_body_mask = k_alert_on_foot_mask;

s_slot_action_handler g_actor_behavior_ally_body =
{
	{
		_behavior_ally_body, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_ally_body_priority, actor_behavior_body_visit_evaluate, actor_behavior_ally_body_start, 0, NONE, {0},
		0, actor_behavior_release_prop, 0, 0, 0, 0, 0
	},
	actor_behavior_body_visit_move, 0, actor_behavior_visit_ally_body_control
};
static c_slot_mask_initializer actor_ally_body_initialize_mask(
	g_actor_behavior_ally_body.head.mask, g_actor_behavior_ally_body_mask);

s_slot_action_handler g_actor_behavior_regroup =
{
	{
		_behavior_regroup, _slot_action, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0,
		actor_behavior_regroup_priority, actor_behavior_regroup_evaluate, actor_behavior_regroup_start, 0, NONE, {0},
		actor_behavior_clear_matching_slot_index, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_regroup_move, 0, slot_proc_nothing
};

// An enemy body can draw the actor away only on the tick the group starts.
s_slot_child g_actor_behavior_postcombat_child_table[] =
{
	{_behavior_enemy_body, 0, _group_start_timer, {0}, k_group_start_unused_delay, 0, 0},
	{_behavior_hold_position, 0, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_postcombat_mask = k_postcombat_states;

s_slot_group_handler g_actor_behavior_postcombat =
{
	{
		_behavior_after_combat, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_postcombat_priority, actor_behavior_postcombat_evaluate, actor_behavior_postcombat_start, 0, NONE, {0},
		0, actor_behavior_release_prop, 0, actor_behavior_postcombat_reset, 0, 0, 0
	},
	actor_behavior_postcombat_choose_initial, (long)NUMBEROF(g_actor_behavior_postcombat_child_table),
	g_actor_behavior_postcombat_child_table
};
static c_slot_mask_initializer actor_postcombat_initialize_mask(
	g_actor_behavior_postcombat.head.mask, g_actor_behavior_postcombat_mask);

s_slot_child g_actor_behavior_postcombat_allies_child_table[] =
{
	{_behavior_ally_body, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_regroup, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_hold_position, 0, NONE, {0}, 0.0f, 0, 0},
};

s_slot_group_handler g_actor_behavior_postcombat_allies =
{
	{
		_behavior_after_combat_allies, _slot_group, 0, k_initial_decision_stamp, 0,
		0, 0, actor_behavior_postcombat_allies_start, 0, NONE, {0},
		0, actor_behavior_release_prop, 0, actor_behavior_postcombat_reset, 0, 0, 0
	},
	actor_behavior_postcombat_choose, (long)NUMBEROF(g_actor_behavior_postcombat_allies_child_table),
	g_actor_behavior_postcombat_allies_child_table
};
static c_slot_mask_initializer actor_postcombat_allies_initialize_mask(
	g_actor_behavior_postcombat_allies.head.mask, g_actor_behavior_postcombat_mask);

long g_actor_behavior_inspect_trigger_mask = k_inspect_states;

s_slot_trigger_handler g_actor_behavior_inspect_trigger =
{
	_behavior_inspect_trigger, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_inspect_trigger
};
static c_slot_mask_initializer actor_inspect_trigger_initialize_mask(
	g_actor_behavior_inspect_trigger.mask, g_actor_behavior_inspect_trigger_mask);

long g_actor_behavior_grenade_probe_trigger_mask = k_grenade_on_foot_mask;

s_slot_trigger_handler g_actor_behavior_grenade_probe =
{
	_behavior_grenade_probe, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_grenade_probe_trigger
};
static c_slot_mask_initializer actor_grenade_probe_initialize_mask(
	g_actor_behavior_grenade_probe.mask, g_actor_behavior_grenade_probe_trigger_mask);

// Updates the regrouping goal and returns true if the actor belongs to a clump and either
// sets a goal or has no search due.
// Search up to 10 units to reach sectors. Choose the closest member of the clump who is
// in a sector the search reaches, is not regrouping and is less than 50 units away by path.
// The distance includes the last stretch from the sector entry to the member.
// A missing clump, a failed search, no suitable partner or a failed goal request gives false.
// @retail 0x1b3fd0
bool __stdcall actor_behavior_regroup_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;
	if (actor->clump_index == NONE)
		result = false;
	else if (actor->can_update_path && !((s_regroup_slot *)slot)->is_search_complete)
	{
		s_character_movement_view *movement =
			(s_character_movement_view *)character_movement_settings_get(actor->character_index);
		actor_update_path_location(actor_index);

		// Search outward on each path update and compare all potential partners against the same path distances.
		s_path_source source;
		memset(&source, 0, sizeof(source));
		source.radius = movement->radius;
		source.can_cross_broken_surfaces = false;
		source.object_index = NONE;
		source.ignored_object_index = NONE;
		source.link_penalty = 0.0f;
		source.has_point = true;
		source.point = actor->path_location.point;
		source.start_sector_index = actor->path_location.sector_index;
		source.distance_limit_valid = true;
		source.distance_limit = k_regroup_search_distance;
		s_path_settings settings;
		actor_build_path_settings(actor_index, &settings);
		byte *scratch = ai_scratch_buffer_get();
		path_search_initialize((s_path_search_state *)scratch, NULL, &settings, &source, 0);

		// Rank other clump members by walking distance, skipping those already regrouping.
		if (path_search_run(scratch))
		{
			s_clump_member_iterator iterator;
			s_actor_view *member;
			iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
			iterator.index = NONE;
			long nearest_partner_index = NONE;
			real shortest_distance = k_regroup_initial_distance;
			while ((member = clump_next_member(&iterator)) != NULL)
			{
				if (member != actor && actor_behavior_find_level(iterator.index, _behavior_regroup) == NONE)
				{
					actor_update_path_location(iterator.index);
					real distance;
					if (path_estimate_distance(scratch, member->path_location.sector_index,
						&member->path_location.point, &distance, 0, 0) &&
						shortest_distance > distance)
					{
						nearest_partner_index = iterator.index;
						shortest_distance = distance;
					}
				}
			}

			// Once the goal is set, keep the partner from starting a regroup of its own.
			if (nearest_partner_index != NONE)
			{
				s_actor_view *partner = actor_get(nearest_partner_index);
				if (actor_set_point_goal(actor_index, &partner->path_location.point,
					partner->path_location.sector_index, partner->unit_index, false))
				{
					actor->arrival_radius_override = k_regroup_arrival_radius;
					((s_regroup_slot *)slot)->partner_index = nearest_partner_index;
					partner->postcombat_regroup_flags.was_chosen_for_regrouping = true;
				}
				else
					result = false;
			}
			else
				result = false;
		}
		else
			result = false;
		ai_scratch_buffer_release(scratch);
	}
	return result;
}

// Tries to plan a grenade throw at the last sighting and always returns no behavior, even on success.
// The actor tries only when sight is blocked near the target and calls out only if the plan succeeds.
// The actor keeps the plan. actor_update_weapon_fire in actor_firing_update.cpp requests the throw
// if the plan passes another check.
// @retail 0x1b4560
short __stdcall actor_behavior_grenade_probe_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	long unit_index;
	if (actor->current_target_prop_ref_index != NONE &&
		(unit_index = actor->unit_index, !unit_animation_blocks_new_action(unit_index)) &&
		g_ai_shared_state->grenades_enabled)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		// The tracking view below gives the grenade planner a path point for the last sighting.
		/* The call is kept out of line to match the original's code. */
#pragma inline_depth(0)
		s_prop_tracking_view *view = prop_view_get_from_ref((s_prop_ref *)node);
#pragma inline_depth()
		if (view && view->visibility == _sight_blocked_near_target && view->last_seen_time >= 0)
		{
			s_character_grenade_settings *grenades =
				(s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
			if (grenades && grenades->throw_setting != NONE &&
				(actor->last_throw_time == NONE ||
				 (g_game_time_globals->game_time - actor->last_throw_time) * g_game_time_globals->seconds_per_tick >=
					grenades->throw_cooldown_time) &&
				random_draw_fraction(&g_random_seeds->deterministic_seed) < grenades->probe_throw_chance &&
				actor->clump_index != NONE &&
				actor_plan_grenade_throw(actor_index, &view->last_seen_position, NONE, false /* tracks_target */))
			{
				ai_dialogue_request_actor_line(_dialogue_grenade_probe, actor_index, 0, node->object_index, NONE);
			}
		}
	}
	return g_actor_behavior_result_none;
}
