// @flags /O2 /arch:SSE /Gr
// Actors searching together share the latest sighting and a time limit in a group record called the joint.
// actor_behavior_joint_search_join compares sightings as actors join.
// actor_behavior_joint_search_choose selects their search actions in order.

#include "base_definitions.h"
#include "actor_datum.h"
#include "actor_behavior.h"
#include "actor_threat_assessment.h"
#include "props.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "actor_behavior_joint_search.h"
#include "simulation_entity_create.h"
#include "ai_clumps.h"
#include "character_tag_accessors.h"
#include "actor_behavior_choice.h"
#include "actor_props.h"
#include "actor_object_knowledge.h"
#include "layout_checks.h"
#include "ai_clump_iterators.h"

enum
{
	k_joint_search_minimum = 1,
	k_joint_search_states = 0x7fc, // Alert states 2 through 9 on foot.
	_grenade_probe_timer = 7,
	_dialogue_joint_search = 0x2a,
	_dialogue_search_end = 0x34
};

#define k_search_callout_seconds 2.0f
#define k_search_invitation_seconds 50.0f
#define k_grenade_probe_delay_seconds 1.0f

struct s_joint_search_slot
{
	s_joint_behavior_state joint; // Last state seen, time left for replies and the actor's place in the group.
	real search_start_time; // The slot stores the tick as a real. The joint stores a long.
	short callout_delay_ticks;
	byte unknown22[0x24 - 0x22];
	long saved_prop_ref_index;
	short distance_grace_ticks;
	short search_limit_ticks;
	byte unknown2c[sizeof(s_slot) - 0x2c];
};

CHECK_SIZE(s_joint_search_slot, sizeof(s_slot));
CHECK_OFFSET(s_joint_search_slot, joint.participant_index, 0x18);
CHECK_OFFSET(s_joint_search_slot, search_start_time, 0x1c);

// The shared record of one joint search, a view of joint_state. s_actor_joint_state is another view of it
// and reads prop_ref_index as target.prop_ref_index.
// A prop reference holds one actor's knowledge of an object. The group keeps the reference
// with the newest observation when a member joins. The node view and full reference share
// a record. Both s_prop_tracking_view and s_prop_view_fields store the last sighting
// as a path point that the search can copy between actors.
struct s_joint_search
{
	short salt;
	short state;
	joint_participant participants[k_maximum_joint_participants];
	short participant_count;
	byte unknown7e[2];
	long search_start_time;
	short distance_grace_ticks;
	short search_limit_ticks;
	long prop_ref_index;
	bool has_requested_closing_line;
	byte unknown8d[sizeof(joint_state) - 0x8d];
};
CHECK_SIZE(s_joint_search, sizeof(joint_state));
CHECK_OFFSET(s_joint_search, prop_ref_index, 0x88);
CHECK_OFFSET(s_joint_search, has_requested_closing_line, 0x8c);

void __stdcall actor_behavior_joint_search_leave(long actor_index, s_slot *slot, s_joint_search *group);

/* Inlining is off here to match the original's code. */
// Write out the pool lookups so they need no calls.
#pragma inline_depth(0)
// Gives joint search high priority for a recently seen target or a live invitation to search
// for the same object. Aggressive pursuit and close approach take precedence.
// @retail 0x1b4680
short __stdcall actor_behavior_joint_search_priority(long actor_index)
{
	short result = k_actor_priority_none;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));

	if (actor->is_pursuing_aggressively || actor->is_close_approach_enabled)
		result = k_actor_priority_none;
	else if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = (s_prop_node_view *)(g_prop_references->data +
			(actor->current_target_prop_ref_index & k_record_pool_index_mask) * sizeof(s_prop_node_view));
		s_prop_tracking_view *view = prop_view_get_from_ref((s_prop_ref *)node);
		bool can_search = false;

		if (view && !view->is_joint_search_complete && actor_get_character_search_settings(actor_index))
		{
			if (view->threat_level == _threat_recently_seen)
				can_search = true;
			else
			{
				s_slot_entry_iterator iterator;
				s_joint_invitation *entry;

				iterator.actor_index = actor_index;
				iterator.reference.block_or_type = _behavior_joint_search;
				iterator.reference.entry_index = NONE;
				for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
				{
					s_actor_joint_state *joint = (s_actor_joint_state *)(g_joint_states->data +
						(entry->joint_index & k_record_pool_index_mask) * sizeof(s_actor_joint_state));

					if (joint->target.prop_ref_index != NONE &&
						((s_prop_node_view *)(g_prop_references->data +
							(joint->target.prop_ref_index & k_record_pool_index_mask) * sizeof(s_prop_node_view)))->object_index == node->object_index)
					{
						can_search = true;
						break;
					}
				}
			}
		}
		if (can_search)
			result = k_actor_priority_high;
	}
	return result;
}
#pragma inline_depth()

// Joins or starts a search for the same object and returns its joint index, or NONE on failure.
// The initiator can search alone. A newcomer inherits the original deadline and exchanges
// sightings with the group.
// Some calls stay out of line to match the original's code.
// @retail 0x1b47b0
long __stdcall actor_behavior_joint_search_join(long actor_index, s_slot *slot)
{
	long joint_index = NONE;
	s_joint_search_slot *state = (s_joint_search_slot *)slot;
	s_actor_view *actor = actor_get(actor_index);
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);

	if (actor->current_target_prop_ref_index != NONE && character)
	{
		// Invitations identify the same target by object, since each actor has its own prop reference.
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_slot_entry_iterator iterator;
		s_joint_invitation *entry;

		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = _behavior_joint_search;
		iterator.reference.entry_index = NONE;
		for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
		{
			s_actor_joint_state *group = joint_state_get(entry->joint_index);

			if (group->target.prop_ref_index != NONE &&
				prop_node_get(group->target.prop_ref_index)->object_index == node->object_index &&
				joint_accept_invitation(actor_index, iterator.reference.entry_index, &state->joint))
			{
				joint_index = entry->joint_index;
				break;
			}
		}

		// Start a new search if none of the invitations worked out.
		if (joint_index == NONE)
		{
			long created = joint_create(actor_index);

			if (created != NONE)
			{
				state->joint.is_initiator = true;
				state->joint.joint_index = created;
			}
			joint_index = created;
		}
		if (joint_index != NONE)
		{
			s_joint_search *joint = (s_joint_search *)joint_state_get(joint_index);

			// The initiator draws both durations once. New arrivals inherit the original deadline.
			if (state->joint.is_initiator)
			{
#pragma inline_depth(0)
				real grace_seconds = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
					character->minimum_grace_time, character->maximum_grace_time);
				real search_seconds = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
					character->minimum_search_time, character->maximum_search_time);
#pragma inline_depth()

				state->search_start_time = (real)g_game_time_globals->game_time;
				state->distance_grace_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * grace_seconds);
				state->search_limit_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * search_seconds);
				joint->search_start_time = (long)state->search_start_time;
				joint->distance_grace_ticks = state->distance_grace_ticks;
				joint->search_limit_ticks = state->search_limit_ticks;
				joint->prop_ref_index = actor->current_target_prop_ref_index;
				joint->has_requested_closing_line = false;
			}
			else
			{
				state->search_start_time = (real)joint->search_start_time;
				state->distance_grace_ticks = joint->distance_grace_ticks;
				state->search_limit_ticks = joint->search_limit_ticks;

				s_prop_observation_view *node_state = prop_node_observation(node);
#pragma inline_depth(0)
				s_prop_tracking_view *view = prop_view_get_from_ref((s_prop_ref *)node);
#pragma inline_depth()
				long shared_prop_ref_index = joint->prop_ref_index;

				// Take a newer sighting from the group. An equal timestamp needs no exchange.
				if (shared_prop_ref_index != NONE)
				{
					s_prop_node_view *target = prop_node_get(shared_prop_ref_index);
					s_prop_observation_view *target_state = prop_node_observation(target);

					if (target_state->sample_ticks > node_state->sample_ticks)
					{
						actor_update_object_knowledge(actor_index, node->object_index, NONE, actor->current_target_prop_ref_index,
							target->actor_index, shared_prop_ref_index);
						if (view)
						{
							s_prop_tracking_view *target_view = prop_view_get_from_ref((s_prop_ref *)target);

							if (target_view)
								view->last_seen_position = target_view->last_seen_position;
						}
						goto done;
					}
					if (target_state->sample_ticks >= node_state->sample_ticks)
						goto done;
				}

				// Offer the newer observation to participants who have a reference to the object.
				for (short member = 0; member < k_maximum_joint_participants; member++)
				{
					long other_index = joint->participants[member].actor_index;

					if (other_index != NONE && joint->participants[member].status == _participant_accepted)
					{
						long other_prop_ref_index = actor_resolve_object_prop(node->object_index, other_index, false);

						if (other_prop_ref_index != NONE)
						{
							actor_update_object_knowledge(other_index, node->object_index, NONE,
								other_prop_ref_index, actor_index, actor->current_target_prop_ref_index);
							if (view && view->last_seen_time != NONE)
							{
								s_prop_view_fields *other_view = prop_view_fields_get(other_prop_ref_index);

								if (other_view)
									other_view->last_seen_position = view->last_seen_position;
							}
						}
					}
				}
				joint->prop_ref_index = actor->current_target_prop_ref_index;
			}
done:
			// Stagger the callouts even when actors join on the same tick.
			real callout_seconds = (slot_random() + 1.0f) * k_search_callout_seconds;
			state->callout_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * callout_seconds);
			state->saved_prop_ref_index = actor->current_target_prop_ref_index;
		}
	}
	return joint_index;
}

// Ends the search if the target or settings are missing or the time limit has passed.
// After the grace period, it also ends the search if the target has moved too far
// from its recorded position. Each actor starts with a callout delay of two to four
// seconds in ticks. Each evaluation that continues the search counts down one tick.
// When the delay expires, the actor may announce the search.
// @retail 0x1b4bd0
short __stdcall actor_behavior_joint_search_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_joint_search_slot *state = (s_joint_search_slot *)slot;
	short result = g_actor_behavior_result_continue;
	real elapsed_ticks = (real)g_game_time_globals->game_time - state->search_start_time;
	s_actor_view *actor = actor_get(actor_index);
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);
	long prop_ref_index = actor->current_target_prop_ref_index;

	bool end_search = true;

	if (prop_ref_index != NONE && character && !(elapsed_ticks > (real)state->search_limit_ticks))
	{
		end_search = false;
		if (elapsed_ticks > (real)state->distance_grace_ticks)
		{
			s_prop_node_view *node = prop_node_get(prop_ref_index);
			point3f position;

			object_get_world_position(node->object_index, &position);
			if (distance3d(&prop_node_observation(node)->position, &position) > character->maximum_target_displacement)
				end_search = true;
		}
	}
	if (end_search)
		result = g_actor_behavior_result_none;

	if (result == g_actor_behavior_result_continue && state->callout_delay_ticks > 0 && prop_ref_index != NONE)
	{
		if (--state->callout_delay_ticks == 0)
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

			if (clump_can_announce_search(node->prop_index, actor_index, actor->clump_index))
				ai_dialogue_request_actor_line(_dialogue_joint_search, actor_index, NULL, node->object_index, NONE);
		}
	}
	return result;
}

/* Inlining is off here to match the original's code. */
#pragma inline_depth(0)
// Choose the next search action in order, return continue to keep the current action,
// or return NONE to end the search. Without a target, return NONE.
// If the target's tracking record requests a restart, consider the actions from the
// beginning on this same decision. A current target must have a tracking record.
// The actor lookup is written out to avoid a call.
// @retail 0x1b4d10
short __stdcall actor_behavior_joint_search_choose(long actor_index, short level, long candidate_slot, long joint_address)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_view));

	actor->aiming_mode = _actor_aim_while_moving;
	actor->aiming_direction_type = _actor_direction_target;
	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_tracking_view *view = prop_view_get_by_index(actor->current_target_prop_ref_index);

		if (view->needs_joint_search_restart)
		{
			view->needs_joint_search_restart = false;
			actor->slots[level].child_index = NONE;
		}
		result = actor_behavior_choose_sequential(actor_index, candidate_slot, level);
	}
	return result;
}
#pragma inline_depth()

// Returns the number of other actors added as candidates for a search invitation. They come from the
// actor's clump, a group of nearby actors on the same team. Even a failed addition can displace an
// existing invitation.
// @retail 0x1b4e70
short __stdcall actor_behavior_joint_search_gather_candidates(long actor_index, long joint_index, long behavior_address, long request_address)
{
	s_actor_view *actor = actor_get(actor_index);
	long count = 0;

	if (actor->clump_index != NONE)
	{
		long next_index = clump_get_by_index(actor->clump_index)->first_actor_index;

		s_actor_view *other;
		long other_index;
		while ((other = clump_step_to_next_member(next_index, other_index)) != NULL)
		{
			if (actor != other && joint_add_candidate(joint_index, other_index, k_joint_invitation_priority, k_joint_default_invitation_score))
				count++;
		}
	}
	return (short)count;
}

// Clears a matching target reference from the actor's search slot and the joint.
// @retail 0x1b4f10
void __stdcall actor_behavior_joint_search_release(long actor_index, s_slot *slot, long prop_ref_index)
{
	s_joint_search_slot *state = (s_joint_search_slot *)slot;

	if (state->saved_prop_ref_index == prop_ref_index)
		state->saved_prop_ref_index = NONE;
	if (state->joint.joint_index != NONE)
	{
		s_actor_joint_state *group = joint_state_get(state->joint.joint_index);

		if (group->target.prop_ref_index == prop_ref_index)
			group->target.prop_ref_index = NONE;
	}
}

// Try these actions in order. Only the first tick offers the leap.
s_slot_child g_actor_behavior_joint_search_child_table[] =
{
	{_behavior_blocker_leap, 0, _group_start_timer, {0}, k_group_start_unused_delay, 0, 0},
	{_behavior_grenade_probe, 0, _grenade_probe_timer, {0}, k_grenade_probe_delay_seconds, 0, 0},
	{_behavior_shoot_blocker, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_inspect_trigger, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_suppressive_fire, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_hold_position, 0, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_joint_search_mask = k_joint_search_states;

s_slot_joint_group_handler g_actor_behavior_joint_search =
{
	{
		{
			_behavior_joint_search, _slot_group, 0, k_initial_decision_stamp, 0,
			actor_behavior_joint_search_priority, actor_behavior_joint_search_evaluate, joint_group_initiate, joint_leave, NONE, {0},
			0, actor_behavior_joint_search_release, 0, 0, 0, 0, k_behavior_is_joint
		},
		joint_choose_behavior, (long)NUMBEROF(g_actor_behavior_joint_search_child_table), g_actor_behavior_joint_search_child_table
	},
	(t_slot_proc)actor_behavior_joint_search_join, (t_slot_release)actor_behavior_joint_search_leave,
	(t_slot_proc4)actor_behavior_joint_search_choose, (t_slot_proc4)actor_behavior_joint_search_gather_candidates,
	k_joint_search_minimum, k_maximum_joint_participants, k_search_invitation_seconds
};
static c_slot_mask_initializer actor_joint_search_initialize_mask(
	g_actor_behavior_joint_search.base.head.mask, g_actor_behavior_joint_search_mask);

// Marks the actor's search finished when it leaves the joint and clears the group's target if it uses
// this actor's reference. One member may announce the end of the search while visual detection is below clear.
// @retail 0x1b4d90
void __stdcall actor_behavior_joint_search_leave(long actor_index, s_slot *slot, s_joint_search *group)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view)
		{
			view->is_joint_search_complete = true;
			if (node->visual_detection_level < _detection_clear && !group->has_requested_closing_line &&
				clump_can_announce_search(node->prop_index, actor_index, actor->clump_index))
			{
				ai_dialogue_request_actor_line(_dialogue_search_end, actor_index, NULL, node->object_index, NONE);
				group->has_requested_closing_line = true;
			}
		}
	}

	if (group->prop_ref_index != NONE && prop_node_get(group->prop_ref_index)->actor_index == actor_index)
		group->prop_ref_index = NONE;
}
