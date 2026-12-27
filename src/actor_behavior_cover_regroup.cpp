// @flags /O2 /arch:SSE /Gr
// Lets allies about to leave cover wait for one another and move out together.
// Start at actor_behavior_cover_regroup_join to see how an actor joins or forms a group.
// actor_behavior_cover_regroup_evaluate decides how long it waits.

#include "base_definitions.h"
#include "actor_behavior.h"
#include "ai_joint_behaviors.h"
#include "props.h"
#include "actor_behavior_cover_regroup.h"
#include "actor_behavior_cover_triggers.h"
#include "x87_round.h"

enum
{
	k_regroup_states = 0x7f8, // Alert states 3 through 9 on foot.
	k_regroup_minimum_participants = 2,
	k_regroup_maximum_participants = 3,
	_dialogue_regroup = 0x86
};

#define k_regroup_distance 4.0f
#define k_regroup_cover_remaining_seconds 4.0f
#define k_regroup_invitation_seconds 4.0f
#define k_regroup_wait_seconds 1.5f
#define k_regroup_ticks_per_distance 10.0f

struct s_cover_regroup_slot
{
	s_joint_behavior_state joint;
	short regroup_wait_ticks;
	byte unknown1e[sizeof(s_slot) - 0x1e];
};

CHECK_SIZE(s_cover_regroup_slot, sizeof(s_slot));
CHECK_OFFSET(s_cover_regroup_slot, joint.joint_index, 0x10);
CHECK_OFFSET(s_cover_regroup_slot, regroup_wait_ticks, 0x1c);

// Returns the straight-line distance between two points.
PRIVATE __forceinline real point3f_distance(point3f const *source_point, point3f const *target_point)
{
	vector3f offset;

	vector3d_from_points3d(source_point, target_point, &offset);
	return (real)sqrt(offset.k * offset.k + offset.j * offset.j + offset.i * offset.i);
}

// Returns true if the ally is less than 4 units away and its reported cover or peek timer is below
// 4 seconds. An ally ready to regroup reports zero ticks. Indefinite cover can leave an old timer
// value in place, and that value still counts.
// Always report the actual distance when requested. Report k_cover_no_timer outside that range
// or when the nearby ally is neither ready to regroup nor using an initialized timer.
// @retail 0x1be9e0
bool actor_ally_is_leaving_cover(long actor_index, long other_index, real *distance, short *ticks)
{
	bool result = false;
	short slot_ticks = k_cover_no_timer;
	s_actor_view *actor = actor_get(actor_index);
	s_actor_view *other = actor_get(other_index);

	real separation = point3f_distance(&actor->position, &other->position);

	if (separation < k_regroup_distance)
	{
		slot_ticks = actor_cover_get_remaining_ticks(other_index);
		if (slot_ticks * g_game_time_globals->seconds_per_tick < k_regroup_cover_remaining_seconds)
			result = true;
	}
	if (distance)
		*distance = separation;
	if (ticks)
		*ticks = slot_ticks;
	return result;
}

// Returns the index of the shared behavior (the joint) the actor joins or starts, or NONE on failure.
// The actor joins the first group it can and declines later invitations. If none succeeds, it tries to form a group.
// @retail 0x1bead0
long __stdcall actor_behavior_cover_regroup_join(long actor_index, s_slot *slot)
{
	s_cover_regroup_slot *state = (s_cover_regroup_slot *)slot;
	long result = NONE;
	s_slot_entry_iterator iterator;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = _behavior_cover_regroup;
	iterator.reference.entry_index = NONE;
	for (s_joint_invitation *entry = joint_next_unexpired_invitation(&iterator);
		entry; entry = joint_next_unexpired_invitation(&iterator))
	{
		if (result == NONE)
		{
			if (joint_accept_invitation(actor_index, iterator.reference.entry_index, &state->joint))
				result = entry->joint_index;
		}
		else
		{
			joint_decline(actor_index, iterator.reference.entry_index);
		}
	}
	if (result == NONE)
	{
		long joint_index = joint_create(actor_index);

		if (joint_index != NONE)
		{
			state->joint.is_initiator = true;
			state->joint.joint_index = joint_index;
		}
		result = joint_index;
	}
	return result;
}

/* Returns continue while the actor waits for replies or finishes its final wait, and NONE to stop.
   A missing target, a target seen even faintly or a recent attacker ends the wait.
   Drop invitations to allies no longer about to leave cover. While replies are pending, stop if
   even accepting them all would leave too few participants. When no replies are pending, start
   a final 1.5-second wait, even if the leader is alone. */
// @retail 0x1beb70
short __stdcall actor_behavior_cover_regroup_evaluate(long actor_index, s_slot *slot, bool candidate_slot)
{
	s_cover_regroup_slot *state = (s_cover_regroup_slot *)slot;
	// The participant view includes each guest's invitation status.
	joint_state *joint = (joint_state *)joint_state_get(state->joint.joint_index);
	short pending_invitees = 0;
	s_actor_view *actor = actor_get(actor_index);
	/* Written this way to match the original's code. */
	bool waiting = false;

	// Without a tracking record, only the target's visual detection level can rule it out here.
	if (actor->prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_tracking_view *view = prop_view_get_from_node((s_prop_datum *)node);

		if (node->visual_detection_level < _detection_faint && (!view || !view->is_recent_attacker))
		{
			// Once the final wait starts, let it run without polling the invitees again.
			if (state->regroup_wait_ticks > 0)
			{
				if (--state->regroup_wait_ticks <= 0)
					return g_actor_behavior_result_none;
			}
			else
			{
				short accepted_count = 0;
				short i;

				// Drop unanswered invitations when the ally is no longer about to leave cover.
				for (i = 0; i < k_maximum_joint_participants; i++)
				{
					joint_participant *participant = &joint->participants[i];

					if (participant->actor_index != NONE)
					{
						if (participant->status == _participant_invited)
						{
							if (actor_ally_is_leaving_cover(actor_index, participant->actor_index, NULL, NULL))
								pending_invitees++;
							else
								joint_reject_participant(state->joint.joint_index, i);
						}
						else if (participant->status == _participant_accepted)
						{
							accepted_count++;
						}
					}
				}

				// The leader counts as accepted. Start the final wait even if the leader is alone.
				if (pending_invitees == 0)
				{
					short result = g_actor_behavior_result_continue;
					real wait_ticks = g_game_time_globals->ticks_per_second * k_regroup_wait_seconds;
					long ticks;

					ticks = real_to_long(wait_ticks);
					state->regroup_wait_ticks = (short)ticks;
					if (accepted_count > 1)
						ai_dialogue_request_actor_line(_dialogue_regroup, actor_index, NULL, NONE, NONE);
					return result;
				}

				// Give up if even accepting every outstanding invitation would leave too few.
				short participants = joint->participant_count + pending_invitees;

				if (participants < k_regroup_minimum_participants)
					return g_actor_behavior_result_none;
			}
		}
		else
			return g_actor_behavior_result_none;
		waiting = true;
	}
	if (!waiting)
		return g_actor_behavior_result_none;
	return g_actor_behavior_result_continue;
}

// Adds nearby members of the actor's group (clump) who are about to leave cover.
// Returns the number added as regroup candidates.
// Favors those closest to the actor and soonest to leave cover.
// Even a failed addition can displace another invitation.
// @retail 0x1bee40
short __stdcall actor_behavior_cover_regroup_gather_candidates(long actor_index, long joint_index,
	long behavior_address, long request_address)
{
	s_actor_view *actor = actor_get(actor_index);
	long count = 0;

	if (actor->clump_index != NONE)
	{
		s_clump_member_iterator iterator;
		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		s_actor_view *other;
		while ((other = clump_next_member(&iterator)) != NULL)
		{
			real distance;
			short ticks;
			if (other != actor && actor_ally_is_leaving_cover(actor_index, iterator.index, &distance, &ticks) &&
				joint_add_candidate(joint_index, iterator.index, k_joint_invitation_priority,
					1.0f / (distance * k_regroup_ticks_per_distance + (real)ticks)))
			{
				count++;
			}
		}
	}
	return (short)count;
}

// Keep the weapon lowered. Request aim at the target while its last position is unchecked and in full view.
// Otherwise look at the last other actor in the list, regardless of its invitation status.
// GAME_BUILD also requests target aim if the target or tracking record is missing.
// The original assumes both exist.
// @retail 0x1bed40
void __stdcall actor_behavior_cover_regroup_control(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	s_actor_view *actor = actor_get(actor_index);
#if GAME_BUILD
	s_prop_view_fields *view = actor->prop_ref_index == NONE ? NULL : prop_node_view(prop_node_get(actor->prop_ref_index));
	if (!view || (view->last_position_visibility <= _perception_full && !view->is_last_position_checked))
#else
	s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_ref_index));

	if (view->last_position_visibility <= _perception_full && !view->is_last_position_checked)
#endif
	{
		actor->aiming_mode = _actor_aim_while_moving;
		actor->aiming_direction_type = _actor_direction_target;
		actor->wants_weapon_lowered = true;
		return;
	}

	long other_unit_index = NONE;
	short i;

	for (i = 0; i < k_maximum_joint_participants; i++)
	{
		long other_index = list->entries[i].actor_index;

		if (other_index != NONE && other_index != actor_index)
			other_unit_index = actor_get(other_index)->unit_index;
	}
	if (other_unit_index != NONE)
	{
		actor->looking_mode = _actor_look_requested;
		actor->looking_direction_type = _actor_direction_object;
		actor->looking_target.object_index = other_unit_index;
		actor->unused_look_parameter = NONE;
	}
	actor->wants_weapon_lowered = true;
}

// The handler gets this mask at startup, as in the original.
long g_actor_behavior_cover_regroup_mask = k_regroup_states;

s_slot_joint_action_handler g_actor_behavior_cover_regroup =
{
	{
		{
			_behavior_cover_regroup, _slot_with_callbacks, 0, k_initial_decision_stamp, 0,
			actor_behavior_priority_high, actor_behavior_cover_regroup_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, 0, 0, 0, 0, k_behavior_is_joint
		},
		joint_update, joint_tick, joint_update_controls
	},
	(t_slot_proc)actor_behavior_cover_regroup_join, 0, (t_slot_release)slot_joint_update_continue, slot_release_nothing,
	actor_behavior_cover_regroup_control, (t_slot_proc4)actor_behavior_cover_regroup_gather_candidates,
	k_regroup_minimum_participants, k_regroup_maximum_participants, k_regroup_invitation_seconds, 0
};
static c_slot_mask_initializer actor_cover_regroup_initialize_mask(
	g_actor_behavior_cover_regroup.base.head.mask, g_actor_behavior_cover_regroup_mask);
