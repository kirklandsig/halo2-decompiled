// @flags /O2 /arch:SSE /Gr
/* Actors waiting after a retreat can rally, which means that they stop retreating and return to the fight.
   They rally in response to a target's range or attention, when the wait runs out, or together with their
   clump, a group of nearby teammates. The rally group at the end of the file lasts until the next decision.
   Then the actor chooses again.
   Also holds the triggers for moving to a squad area, crouching and throwing grenades at targets on foot or in
   vehicles. The grenade and crouch triggers issue requests without choosing another behavior.
   actor_behavior_priority_high supplies a fixed priority to several groups and actions.
   Start at actor_behavior_retreat_wait_choose, near the end. */

#include "base_definitions.h"
#include "unit_record.h"
#include "actor_behavior.h"
#include "actor_behavior_retreat.h"
#include "props.h"
#include "unit_dialogue_state.h"
#include "ai_joint_behaviors.h"
#include "ai_actor.h"
#include "actor_path_settings.h"
#include "hud_messages.h"
#include <string.h>
#include "actor_behavior_rally.h"
#include "path_node_bindings.h"
#include "character_tag_accessors.h"
#include "game_difficulty_table.h"
#include "actor_behavior_squad_area.h"
#include "random_fraction.h"
#include "ai.h"
#include "ai_path_locations.h"
#include "actor_grenade_preparation.h"
#include "actor_behavior_retreat_start.h"
#include "path.h"
#include "unit_animation_control.h"

enum
{
	k_minimum_rally_participants = 2,
	_rally_retry_timer = 11, /* index in s_actor_view::times */
	k_move_while_crouched_flag = 1,
	_grenade_chance_modifier = 0x17, /* These two are rows of the difficulty table (game_difficulty_table.h). */
	_grenade_cooldown_modifier = 0x18,
	_dialogue_vehicle_grenade = 0x1c,
	k_retreat_wait_fallback_line = 0xd
};

#define k_rally_invitation_seconds 1.0f
#define k_rally_retry_seconds 2.0f
#define k_frequent_infantry_throw_chance 0.5f
#define k_frequent_vehicle_throw_chance 1.0f
#define k_vehicle_grenade_lead_seconds 1.5f
#define k_minimum_wait_callout_seconds 2.0f

/* What an actor remembers while it waits after a retreat. */
struct s_actor_retreat_wait_state
{
	short initial_delay_ticks; /* Postpones the choice among the group's children. Another retreat can still start. */
	short rally_timeout_ticks; /* Expiry requests a rally if the threat remains. */
	short dialogue_delay_ticks; /* Idle, quiet ticks before the next callout attempt. */
	bool has_watch_point;
	byte unknown07;
	s_path_node_position watch_point; /* Where the threat is likely to appear. */
};
CHECK_SIZE(s_actor_retreat_wait_state, 0x18);
CHECK_OFFSET(s_actor_retreat_wait_state, watch_point, 8);

/* A slot with that state. The start of the wait writes through the slot itself, to match the original's code. */
struct s_retreat_wait_slot
{
	s_slot_header header;
	s_actor_retreat_wait_state wait;
};
CHECK_SIZE(s_retreat_wait_slot, 0x24);
CHECK_OFFSET(s_retreat_wait_slot, wait, offsetof(s_slot, local_variables));

// The fields of a joint that a rally uses. A joint is the record of a behavior that several actors share.
// The initiator sets is_ready_to_rally to signal the other participants.
struct s_rally_joint
{
	byte unknown00[2];
	short state;
	byte unknown04[0x7c - 0x4];
	short participant_count;
	byte unknown7e[2];
	bool is_ready_to_rally;
	bool should_abort;
	byte unknown82[0xbc - 0x82];
};

CHECK_SIZE(s_rally_joint, 0xbc);
CHECK_OFFSET(s_rally_joint, is_ready_to_rally, 0x80);

// The character's limits on smoothed threat. Above the first the actor crouches, below the second it stands.
struct s_character_crouch_thresholds
{
	byte unknown00[4];
	real crouch_threshold;
	real stand_threshold;
};

CHECK_SIZE(s_character_crouch_thresholds, 0xc);
CHECK_OFFSET(s_character_crouch_thresholds, crouch_threshold, 4);

/* Draw from 0 to 1 with the deterministic seed. Keep the macro to match the original's code. */
#define AI_RANDOM_REAL() \
	(g_random_seeds->deterministic_seed = (int)k_random_multiplier * g_random_seeds->deterministic_seed + (int)k_random_increment, \
	(real)(g_random_seeds->deterministic_seed >> (int)k_random_result_shift) * k_slot_random_scale)

short __stdcall actor_behavior_retreat_wait_choose(long actor_index, short level, t_slot_choice_argument candidate_slot);

// Triggers a rally when a clearly perceived target comes within the distance set by the character.
// @retail 0x1adba0
short __stdcall actor_behavior_rally_range_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *prop = prop_node_get(actor->current_target_prop_ref_index);
		if (prop->visual_detection_level >= _detection_clear)
		{
			s_character_retreat_settings *retreat = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);
			if (retreat && retreat->rally_distance >= prop->distance)
				result = _behavior_rally;
		}
	}
	return result;
}

// Returns the tracking view for a prop, an object known to the actor, or null without a tracking record.
// Only tracked props have attention scores.
// Keep this lookup inline for the original compiler.
PRIVATE __forceinline s_prop_tracking_view *prop_node_find_perception(s_prop_node_view *prop)
{
	s_prop_tracking_view *view = NULL;
	if (prop->tracking_index != NONE)
	{
		s_prop_tracking *tracking = (s_prop_tracking *)(g_prop_trackings->data +
			(prop->tracking_index & k_record_pool_index_mask) * (long)sizeof(s_prop_tracking));
		if (tracking)
			view = &tracking->view;
	}
	return view;
}

// Triggers a rally when a perceived target pays the actor less attention than the character's threshold.
// @retail 0x1adc20
short __stdcall actor_behavior_rally_attention_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_character_retreat_settings *retreat = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);
		if (retreat)
		{
			s_prop_node_view *prop = prop_node_get(actor->current_target_prop_ref_index);
			s_prop_tracking_view *view = prop_node_find_perception(prop);
			if (view && prop->visual_detection_level > _detection_none && retreat->attention_threshold > view->enemy_attention)
				result = _behavior_rally;
		}
	}
	return result;
}

// Returns a fixed priority of three for several behaviors.
// @retail 0x1adcd0
short __stdcall actor_behavior_priority_high(long actor_index)
{
	return k_actor_priority_high;
}

// Decides whether to rally, keep waiting or give up.
// Once the joint behavior is running, the initiator signals a rally if another participant remains.
// If alone, it gives up. Other participants wait for the rally signal or for should_abort, which nothing
// in this file sets.
// @retail 0x1adce0
short __stdcall actor_behavior_joint_rally_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_joint_behavior_state *state = (s_joint_behavior_state *)slot;
	short result = g_actor_behavior_result_continue;
	s_rally_joint *joint = (s_rally_joint *)joint_state_get(state->joint_index);

	if (state->is_initiator)
	{
		if (joint->state == _joint_active)
		{
			if (joint->participant_count < k_minimum_rally_participants)
			{
				result = g_actor_behavior_result_none;
			}
			else
			{
				joint->is_ready_to_rally = true;
				result = _behavior_rally;
			}
		}
	}
	else if (joint->is_ready_to_rally)
	{
		result = _behavior_rally;
	}
	else if (joint->should_abort)
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Returns the index of the joint the actor joins or starts, or NONE on failure. The joint is the shared
// record of the actors who rally together.
// The actor tries invitations first and saves the joint index in its slot.
// @retail 0x1add50
long __stdcall actor_behavior_joint_rally_join(long actor_index, s_slot *slot)
{
	s_joint_behavior_state *state = (s_joint_behavior_state *)slot;
	s_slot_entry_iterator iterator;
	s_joint_invitation *invitation;
	long joint_index;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = _behavior_joint_rally;
	iterator.reference.entry_index = NONE;
	for (invitation = joint_next_unexpired_invitation(&iterator); invitation;
		invitation = joint_next_unexpired_invitation(&iterator))
	{
		if (joint_accept_invitation(actor_index, iterator.reference.entry_index, state))
		{
			joint_index = invitation->joint_index;
			if (joint_index != NONE)
				return joint_index;
			break;
		}
	}
	joint_index = joint_create(actor_index);
	if (joint_index != NONE)
	{
		state->is_initiator = true;
		state->joint_index = joint_index;
	}
	return joint_index;
}

// Adds other clump members as rally candidates and returns the number added. joint_initiate sends the invitations.
// @retail 0x1addd0
short __stdcall actor_behavior_joint_rally_gather_candidates(long actor_index, long joint_index, s_slot *slot, long invitation_request)
{
	short count = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_index != NONE)
	{
		s_clump_member_iterator iterator;
		s_actor_view *member;
		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;
		while ((member = clump_next_member(&iterator)) != NULL)
		{
			if (actor != member &&
				joint_add_candidate(joint_index, iterator.index, k_joint_invitation_priority, k_joint_default_invitation_score))
				count++;
		}
	}
	return count;
}

// Ends the wait if the threat disappears. When the timer expires it requests a rally and bars the wait for
// the rest of this decision.
// @retail 0x1ade70
short __stdcall actor_behavior_retreat_wait_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_retreat_wait_state *state = &((s_retreat_wait_slot *)slot)->wait;
	short result;

	if (actor_get(actor_index)->threat_prop_ref_index == NONE)
	{
		result = g_actor_behavior_result_none;
		goto done;
	}
	if (state->rally_timeout_ticks <= 0)
	{
		g_actor_behavior_handler_table[_behavior_retreat_wait]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
		result = _behavior_rally;
		goto done;
	}
	result = g_actor_behavior_result_continue;
done:
	return result;
}

// Draws a random duration between the two bounds.
PRIVATE __forceinline real actor_random_wait_duration(real minimum, real maximum)
{
	return (real)(minimum + (maximum - minimum) * AI_RANDOM_REAL());
}

// Starts the wait and returns true if the character has retreat settings.
// Draws the initial delay and maximum wait from those settings and resets the counters.
// @retail 0x1aded0
bool __stdcall actor_behavior_retreat_wait_start(long actor_index, s_slot *slot)
{
	s_retreat_wait_slot *waiting = (s_retreat_wait_slot *)slot;
	bool result = true;
	s_character_retreat_settings *retreat = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

	if (retreat)
	{
		real delay = actor_random_wait_duration(retreat->minimum_delay_time, retreat->maximum_delay_time);
		real duration = actor_random_wait_duration(retreat->minimum_wait_time, retreat->maximum_wait_time);
		waiting->wait.initial_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * delay);
		{
			long timeout_ticks = real_to_long(g_game_time_globals->ticks_per_second * duration);
			waiting->wait.dialogue_delay_ticks = 0;
			waiting->wait.has_watch_point = false;
			waiting->wait.rally_timeout_ticks = (short)timeout_ticks;
		}
	}
	else
		result = false;
	return result;
}

// Forgets the watched point when the actor's locations in the level are cleared.
// @retail 0x1ae350
void __stdcall actor_behavior_forget_watch_point(long actor_index, s_slot *slot)
{
	s_actor_retreat_wait_state *state = &((s_retreat_wait_slot *)slot)->wait;

	state->has_watch_point = false;
}

// Selects the squad area behavior for an aggressive actor whose squad has an area to reach.
// @retail 0x1ae360
short __stdcall actor_behavior_squad_area_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->is_pursuing_aggressively && actor_behavior_squad_area_priority(actor_index) > k_actor_priority_none)
		result = _behavior_squad_area;
	return result;
}

// Returns whether the actor should crouch. It crouches when the smoothed threat exceeds the crouch
// threshold and stands when it falls below the stand threshold. Between them it keeps its stance.
PRIVATE __forceinline bool actor_crouch_is_requested(s_actor_view *actor, s_character_crouch_thresholds *thresholds)
{
	bool crouch = actor->is_crouching;
	real threat = actor->smoothed_threat;
	if (!crouch && threat > thresholds->crouch_threshold)
		return true;
	if (actor->is_crouching && thresholds->stand_threshold > threat)
		return false;
	return crouch;
}

// Sets whether the actor should crouch at rest and while moving according to the threat level.
// Requests a stop if the actor should crouch and the character cannot move in a crouch.
// @retail 0x1ae3b0
short __stdcall actor_behavior_crouch_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_crouch_thresholds *thresholds =
		(s_character_crouch_thresholds *)actor_get_character_crouch_settings(actor_index);

	if (thresholds)
	{
		bool crouch = actor_crouch_is_requested(actor, thresholds);
		actor->should_crouch_at_rest = crouch;
		actor->should_crouch_while_moving = crouch;
		if (crouch && !(((s_character_movement_view *)character_movement_settings_get(actor->character_index))->flags &
			k_move_while_crouched_flag))
			actor->should_stop_moving = true;
	}
	return g_actor_behavior_result_none;
}

// A handler's mask names the alert states and movement modes in which its behavior may run.
// At startup each initializer below copies the preceding global into the handler's zero mask.
long g_actor_behavior_rally_range_trigger_mask = k_rally_and_retreat_states;

s_slot_trigger_handler g_actor_behavior_rally_range =
{
	_behavior_rally_range, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_rally_range_trigger
};
static c_slot_mask_initializer actor_rally_range_initialize_mask(
	g_actor_behavior_rally_range.mask, g_actor_behavior_rally_range_trigger_mask);

long g_actor_behavior_rally_attention_trigger_mask = k_rally_and_retreat_states;

s_slot_trigger_handler g_actor_behavior_rally_attention =
{
	_behavior_rally_attention, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_rally_attention_trigger
};
static c_slot_mask_initializer actor_rally_attention_initialize_mask(
	g_actor_behavior_rally_attention.mask, g_actor_behavior_rally_attention_trigger_mask);

long g_actor_behavior_joint_rally_mask = k_any_alert_on_foot_or_driver_mask;

s_slot_joint_action_handler g_actor_behavior_joint_rally =
{
	{
		{
			_behavior_joint_rally, _slot_action, 0, k_initial_decision_stamp, 0,
			actor_behavior_priority_high, actor_behavior_joint_rally_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, 0, 0, 0, 0, k_behavior_is_joint
		},
		joint_update, joint_tick, joint_update_controls
	},
	(t_slot_proc)actor_behavior_joint_rally_join, 0, 0, 0, 0, (t_slot_proc4)actor_behavior_joint_rally_gather_candidates,
	k_minimum_rally_participants, k_maximum_joint_participants, k_rally_invitation_seconds, 0
};
static c_slot_mask_initializer actor_joint_rally_initialize_mask(
	g_actor_behavior_joint_rally.base.head.mask, g_actor_behavior_joint_rally_mask);

s_slot_child g_actor_behavior_retreat_wait_child_table[] =
{
	{_behavior_rally_attention, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_rally_range, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_retreat, k_child_can_interrupt_flag, NONE, {0}, 0.0f, 0, 0},
	{_behavior_joint_rally, k_child_can_interrupt_flag, _rally_retry_timer, {0}, k_rally_retry_seconds, 0, 0},
};

long g_actor_behavior_retreat_wait_mask = k_alert_states_2_to_9;

s_slot_group_handler g_actor_behavior_retreat_wait =
{
	{
		_behavior_retreat_wait, _slot_group, 0, k_initial_decision_stamp, 0,
		actor_behavior_priority_high, actor_behavior_retreat_wait_evaluate, actor_behavior_retreat_wait_start, 0, NONE, {0},
		0, 0, 0, actor_behavior_forget_watch_point, 0, 0, 0
	},
	actor_behavior_retreat_wait_choose, (long)NUMBEROF(g_actor_behavior_retreat_wait_child_table),
	g_actor_behavior_retreat_wait_child_table
};
static c_slot_mask_initializer actor_retreat_wait_initialize_mask(
	g_actor_behavior_retreat_wait.head.mask, g_actor_behavior_retreat_wait_mask);

s_slot_trigger_handler g_actor_behavior_squad_area_trigger =
{
	_behavior_squad_area_trigger, _slot_trigger, NONE, k_initial_decision_stamp, 0, actor_behavior_squad_area_trigger
};

long g_actor_behavior_crouch_trigger_mask = k_alert_on_foot_mask;

s_slot_trigger_handler g_actor_behavior_crouch_trigger =
{
	_behavior_crouch_trigger, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_crouch_trigger
};
static c_slot_mask_initializer actor_crouch_trigger_initialize_mask(
	g_actor_behavior_crouch_trigger.mask, g_actor_behavior_crouch_trigger_mask);

// Tries to plan a grenade throw at a target outside a vehicle after the cooldown and chance checks.
// The difficulty scales the cooldown and the chance. It scales the chance before the conversion to a
// per-tick probability.
// The skull for grenades without a pause (campaign_modifier_is_active) skips the cooldown
// and sets the chance to one half each tick.
// @retail 0x1ae680
short __stdcall actor_behavior_infantry_grenade_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->current_target_prop_ref_index != NONE && !actor->is_pursuing_aggressively)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		if (node->state >= _prop_perceived && node->state <= _prop_just_lost &&
			prop_node_observation(node)->vehicle_index == NONE)
		{
			long unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				s_character_grenade_settings *settings =
					(s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
				if (g_ai_shared_state->grenades_enabled && settings && settings->throw_setting != NONE)
				{
					long current_time = g_game_time_globals->game_time;
					real cooldown_seconds = game_get_campaign_modifier(_grenade_cooldown_modifier) * settings->throw_cooldown_time;
					long previous_throw_time = actor->last_throw_time;
					if (previous_throw_time == NONE || campaign_modifier_is_active(_campaign_modifier_grenades_without_pause) ||
						(real)(current_time - previous_throw_time) * g_game_time_globals->seconds_per_tick >= cooldown_seconds)
					{
						real throw_chance = ai_probability_per_tick(
							game_get_campaign_modifier(_grenade_chance_modifier) * settings->infantry_throw_chance);
						if (campaign_modifier_is_active(_campaign_modifier_grenades_without_pause))
							throw_chance = k_frequent_infantry_throw_chance;
						if (throw_chance > random_draw_fraction(&g_random_seeds->deterministic_seed) &&
							actor->clump_index != NONE)
						{
							prop_update_path_location(actor->current_target_prop_ref_index);
							// tracks_target lets the actor try to update its aim at release.
							actor_plan_grenade_throw(actor_index, &prop_node_observation(node)->path_position, actor->current_target_prop_ref_index,
								true /* tracks_target */);
						}
					}
				}
			}
		}
	}
	return g_actor_behavior_result_none;
}

long g_actor_behavior_infantry_grenade_trigger_mask = k_alert_on_foot_mask;

s_slot_trigger_handler g_actor_behavior_infantry_grenade =
{
	_behavior_infantry_grenade, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_infantry_grenade_trigger
};
static c_slot_mask_initializer actor_infantry_grenade_initialize_mask(
	g_actor_behavior_infantry_grenade.mask, g_actor_behavior_infantry_grenade_trigger_mask);

// Plans a grenade throw ahead of a target in a vehicle and requests a callout if the plan succeeds.
// The trigger returns NONE even when it plans a throw.
// The difficulty scales the cooldown and the chance. It scales the chance after the conversion to a
// per-tick probability.
// The skull for grenades without a pause (campaign_modifier_is_active) skips the cooldown
// and sets the chance to one. The chance test still fails if the draw is exactly one.
// @retail 0x1ae440
short __stdcall actor_behavior_vehicle_grenade_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->current_target_prop_ref_index != NONE)
	{
		long unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index) && g_ai_shared_state->grenades_enabled)
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
			s_prop_observation_view *target_state = prop_node_observation(node);
			if (node->state >= _prop_perceived && node->state <= _prop_just_lost && target_state->vehicle_index != NONE)
			{
				s_character_grenade_settings *settings =
					(s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
				if (settings && settings->throw_setting != NONE)
				{
					real cooldown_seconds = game_get_campaign_modifier(_grenade_cooldown_modifier) * settings->throw_cooldown_time;
					long previous_throw_time = actor->last_throw_time;
					if (previous_throw_time == NONE || campaign_modifier_is_active(_campaign_modifier_grenades_without_pause) ||
						(real)(g_game_time_globals->game_time - previous_throw_time) *
							g_game_time_globals->seconds_per_tick >= cooldown_seconds)
					{
						real throw_chance = ai_probability_per_tick(settings->vehicle_throw_chance) *
							game_get_campaign_modifier(_grenade_chance_modifier);
						if (campaign_modifier_is_active(_campaign_modifier_grenades_without_pause))
							throw_chance = k_frequent_vehicle_throw_chance;
						if (throw_chance > random_draw_fraction(&g_random_seeds->deterministic_seed) &&
							actor->clump_index != NONE)
						{
							// Lead the vehicle in the path node's frame and aim at that fixed point.
							prop_update_path_location(actor->current_target_prop_ref_index);
							// Only the full observation names the velocity. The two pointers
							// to the same target stay separate to match the original code.
							s_actor_object_observation *target_motion = (s_actor_object_observation *)target_state;
							vector3f path_velocity;
							path_node_vector_from_world(target_state->path_position.binding_index,
								&target_motion->velocity, &path_velocity);
							s_path_node_position predicted_location = target_state->path_position;
							predicted_location.point.x += path_velocity.i * k_vehicle_grenade_lead_seconds;
							predicted_location.point.y += path_velocity.j * k_vehicle_grenade_lead_seconds;
							predicted_location.point.z += path_velocity.k * k_vehicle_grenade_lead_seconds;
							if (actor_plan_grenade_throw(actor_index, &predicted_location, actor->current_target_prop_ref_index,
								false /* tracks_target */))
								ai_dialogue_request_actor_line(_dialogue_vehicle_grenade, actor_index,
									NULL, node->object_index, NONE);
						}
					}
				}
			}
		}
	}
	return g_actor_behavior_result_none;
}

long g_actor_behavior_vehicle_grenade_trigger_mask = k_grenade_on_foot_mask;

s_slot_trigger_handler g_actor_behavior_vehicle_grenade =
{
	_behavior_vehicle_grenade, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_vehicle_grenade_trigger
};
static c_slot_mask_initializer actor_vehicle_grenade_initialize_mask(
	g_actor_behavior_vehicle_grenade.mask, g_actor_behavior_vehicle_grenade_trigger_mask);

// This view names the point and sector in the path search's destination storage.
struct s_retreat_path_destination
{
	byte unknown00[0x54];
	bool has_destination;
	byte unknown55[3];
	s_path_node_position destination;
	long destination_sector_index;
	real destination_radius;
};

CHECK_SIZE(s_retreat_path_destination, 0x70);
CHECK_OFFSET(s_retreat_path_destination, destination, 0x58);
CHECK_OFFSET(s_retreat_path_destination, destination_radius, 0x6c);

// Chooses whether to retreat again, try to rally or rest while waiting.
// The actor watches the threat's likely approach. Another retreat can interrupt even the initial delay.
// @retail 0x1adff0
short __stdcall actor_behavior_retreat_wait_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_retreat_wait_state *wait_state = &((s_retreat_wait_slot *)&actor->slots[level])->wait;
	short result = g_actor_behavior_result_none;

	// The initial delay postpones the choice among children by priority. The actor can still retreat
	// or rest during the delay. The delay counts against the total wait for a rally.
	actor->should_crouch_at_rest = true;
	if (wait_state->initial_delay_ticks > 0)
		wait_state->initial_delay_ticks--;
	if (wait_state->rally_timeout_ticks > 0)
		wait_state->rally_timeout_ticks--;

	// Search from the threat towards the actor to find where the threat could appear.
	if (actor->can_update_path && actor->threat_prop_ref_index != NONE)
	{
		s_character_movement_view *movement_settings =
			(s_character_movement_view *)character_movement_settings_get(actor->character_index);
		s_prop_node_view *threat_prop = prop_node_get(actor->threat_prop_ref_index);
		s_prop_observation_view *threat_state = prop_node_observation(threat_prop);
		wait_state->has_watch_point = false;
		if (threat_prop->state >= _prop_perceived)
			prop_update_path_location(actor->threat_prop_ref_index);
		s_path_settings settings;
		actor_build_path_settings(actor_index, &settings);
		long threat_object_index = threat_state->vehicle_index == NONE ? threat_prop->object_index : threat_state->vehicle_index;
		s_path_source source;
		memset(&source, 0, sizeof(source));
		source.radius = movement_settings->radius;
		source.can_cross_broken_surfaces = false;
		source.object_index = threat_object_index;
		source.link_penalty = 0.0f;
		source.has_point = true;
		source.point = threat_state->path_position;
		source.start_sector_index = threat_state->sector_index;
		source.ignored_object_index = actor->unit_index;

		// The actor's current place is the destination. path_set_destination makes the same stores, which the
		// original has inline here.
		byte *scratch = ai_scratch_buffer_get();
		path_search_initialize((s_path_search_state *)scratch, NULL, &settings, &source, 0);
		actor_update_path_location(actor_index);
		s_retreat_path_destination *search_destination = (s_retreat_path_destination *)scratch;
		long actor_sector_index = actor->path_location.sector_index;
		search_destination->has_destination = true;
		search_destination->destination = actor->path_location.point;
		search_destination->destination_sector_index = actor_sector_index;
		search_destination->destination_radius = 0.0f;
		if (path_search_run(scratch))
		{
			// Trace back from the actor toward the threat as far as a straight segment reaches.
			bool is_path_start;
			wait_state->has_watch_point = path_find_approach_point((s_path_search_state *)scratch,
				&actor->path_location.point, actor->path_location.sector_index,
				&is_path_start, &wait_state->watch_point);
		}
		ai_scratch_buffer_release(scratch);
	}

	// Aim at the approach in world space, even when the path follows a moving object.
	if (wait_state->has_watch_point)
	{
		point3f watch_position;
		path_point_get_world_position(&wait_state->watch_point, &watch_position);
		actor->aiming_mode = _actor_aim_while_moving;
		actor->aiming_direction_type = _actor_direction_point;
		actor->aiming_target.point = watch_position;
	}

	// Give retreat first choice before considering a rally.
	if (actor_behavior_retreat_priority(actor_index) >= k_retreat_priority && slot_type_enabled(_behavior_retreat))
		result = _behavior_retreat;
	else if (wait_state->initial_delay_ticks == 0)
		result = actor_behavior_choose_prioritized(actor_index, level, candidate_slot);

	// Count down to the next callout only while idle and quiet.
	if (result == g_actor_behavior_result_none)
	{
		long speaker_index = actor->unit_index;
		s_unit_record *unit = (s_unit_record *)ai_object_get(speaker_index);
		// Each unit stores the byte offset of its dialogue state.
		short dialogue_state_offset = unit->dialogue_offset;
		if (((s_unit_dialogue_state *)((byte *)unit + dialogue_state_offset))->request.priority > 0)
			result = _behavior_at_rest;
		else if (wait_state->dialogue_delay_ticks > 0)
		{
			wait_state->dialogue_delay_ticks--;
			result = _behavior_at_rest;
		}
		else
		{
			unit_dialogue_request_entry(NONE, k_retreat_wait_fallback_line, speaker_index, k_retreat_dialogue_priority, NULL);
			wait_state->dialogue_delay_ticks = (short)real_to_long(
				(AI_RANDOM_REAL() + k_minimum_wait_callout_seconds) * g_game_time_globals->ticks_per_second);
			result = _behavior_at_rest;
		}
	}
	return result;
}

// The rally group's only listed child is at rest. If the chooser returns NONE, this function returns combat.
// @retail 0x1a83b0
short __stdcall actor_behavior_rally_choose(long actor_index, short level, t_slot_choice_argument candidate_slot)
{
	short result = actor_behavior_choose_prioritized(actor_index, level, candidate_slot);

	if (result == g_actor_behavior_result_none)
		result = _behavior_combat;
	return result;
}

s_slot_child g_actor_behavior_rally_child_table[] =
{
	{_behavior_at_rest, 0, NONE, {0}, 0.0f, 0, 0},
};

// Alert states 2 to 9, on foot or in any seat. The handler gets this mask at startup, as in the original.
long g_actor_behavior_rally_mask = k_alert_states_2_to_9;

s_slot_group_handler g_actor_behavior_rally_group =
{
	{
		_behavior_rally, _slot_group, 0, k_initial_decision_stamp, 0,
		0, actor_behavior_evaluate_finish, slot_start_true, slot_proc_nothing, _behavior_top, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_rally_choose, (long)NUMBEROF(g_actor_behavior_rally_child_table), g_actor_behavior_rally_child_table
};
static c_slot_mask_initializer actor_rally_group_initialize_mask(g_actor_behavior_rally_group.head.mask, g_actor_behavior_rally_mask);
