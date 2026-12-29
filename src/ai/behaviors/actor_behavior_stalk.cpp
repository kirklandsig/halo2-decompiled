// @flags /O2 /Ob1 /arch:SSE /Gr
/* In the stalk behavior (_behavior_stalk), an actor sneaks up on an inattentive target and attacks at close range.
   It can invite members of its clump, a group of nearby teammates, to follow a little way behind.
   The initiator and its followers share one behavior, called a joint (ai_joint_behaviors.cpp).
   Start at actor_behavior_stalk_priority to see who can stalk. Then follow actor_behavior_stalk_join
   to see how the actors agree on a target. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_behavior.h"
#include "ai_joint_behaviors.h"
#include "props.h"
#include "actor_behavior_stalk.h"
#include "actor_threat_assessment.h"
#include "object_queries.h"
#include "actor_props.h"
#include "port_differences.h"

enum
{
	k_stalk_priority = 3,
	k_stalk_target_change_alert_state = 4,
	k_stalk_minimum_participants = 1
};

#define k_stalk_minimum_distance 1.6f
#define k_stalk_maximum_distance 15.0f
#define k_stalk_maximum_speed 1.0f
// Attention estimates from 0 to 1 how much the enemy minds the actor (prop_update_enemy_attention).
// For a clearly seen enemy, sideways gives 0.3 and facing the actor gives at least 0.6.
// Recent attackers get 1. Attention falls gradually, so turning sideways may still leave it too high to stalk.
#define k_stalk_attention_limit 0.31
#define k_stalk_melee_distance 0.8f
#define k_stalk_leader_radius 0.3f
#define k_stalk_follower_radius 3.5f
#define k_stalk_invitation_seconds 1.0f
#define k_stalk_duration_seconds 10.0f

// What one participant of a stalk keeps in its behavior slot. Each has its own prop reference, the record of
// what it knows about the shared target.
struct s_stalk_slot
{
	s_joint_behavior_state joint;
	long prop_ref_index;
	long remaining_ticks;
	byte unknown24[sizeof(s_slot) - 0x24];
};

CHECK_OFFSET(joint_participant, priority, 6);
CHECK_SIZE(s_stalk_slot, sizeof(s_slot));
CHECK_OFFSET(s_stalk_slot, prop_ref_index, 0x1c);
CHECK_OFFSET(s_stalk_slot, remaining_ticks, 0x20);

long __stdcall actor_behavior_stalk_join(long actor_index, s_slot *slot);

// Counts down the time left to reach the target.
// @retail 0x1b8360
void __stdcall actor_behavior_stalk_tick(long actor_index, s_slot *slot, long joint_address)
{
	s_stalk_slot *state = (s_stalk_slot *)slot;

	state->remaining_ticks--;
}

// Makes the actor crouch, at rest and on the move, and aim at its target.
// @retail 0x1b8370
void __stdcall actor_behavior_stalk_sneak_up_crouch(long actor_index, s_slot *slot, s_joint_control_view *joint)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = _actor_aim_to_fire;
	actor->aiming_direction_type = _actor_direction_target;
	actor->should_crouch_at_rest = true;
	actor->should_crouch_while_moving = true;
}

// Clears the joint's target when that object is deleted.
// @retail 0x1b8460
void __stdcall actor_behavior_stalk_release(long actor_index, s_slot *slot, long object_index)
{
	s_stalk_slot *state = (s_stalk_slot *)slot;
	s_actor_joint_state *joint = joint_state_get(state->joint.joint_index);

	if (joint->target.object_or_leader_index == object_index)
		joint->target.object_or_leader_index = NONE;
}

// Decides whether the actor can stalk a target and at what priority. The first usable invitation supplies
// the priority. Only a clump member without an invitation can propose a stalk of its own.
// Actors at alert state 4 or higher decline invitations to switch targets. This includes every
// state the stalk handler admits.
// @retail 0x1b7e40
short __stdcall actor_behavior_stalk_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long prop_ref_index = actor->current_target_prop_ref_index;
	s_prop_node_view *node = NULL;
	if (prop_ref_index != NONE)
		node = prop_node_get(prop_ref_index);
	s_prop_node_view *target;
	short priority = k_actor_priority_none;
	if (actor_has_joint_invitation(actor_index, _behavior_stalk))
	{
		s_slot_entry_iterator iterator;
		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = _behavior_stalk;
		iterator.reference.entry_index = NONE;
		while (joint_next_unexpired_invitation(&iterator))
		{
			short invitation_index = iterator.reference.entry_index;
			// s_actor_joint_state names the target. joint_state gives each participant's priority.
			s_actor_joint_state *joint = joint_state_get(actor->joint_invitations[invitation_index].joint_index);
			if (node && joint->target.object_or_leader_index == node->object_index)
			{
				target = node;
				priority = ((joint_state *)joint)->participants[
					actor->joint_invitations[invitation_index].participant_index].priority;
			}
			else
			{
				long invited_prop_ref_index;
				if (actor->alert_state >= k_stalk_target_change_alert_state ||
					(invited_prop_ref_index = actor_resolve_object_prop(
						joint->target.object_or_leader_index, actor_index, false)) == NONE)
				{
					joint_decline(actor_index, iterator.reference.entry_index);
					continue;
				}
				target = prop_node_get(invited_prop_ref_index);
				priority = ((joint_state *)joint)->participants[
					actor->joint_invitations[invitation_index].participant_index].priority;
			}
			break;
		}
	}
	else if (actor->clump_index != NONE && node)
	{
		target = prop_node_get(prop_ref_index);
		if (target->visual_detection_level >= _detection_clear)
			priority = k_stalk_priority;
	}
	// Check speed and attention on the proposed target, but reachability on the current one.
	if (priority > k_actor_priority_none)
	{
		s_actor_object_observation *state = prop_observation_get_from_ref((s_prop_ref *)target);
		s_prop_view_fields *view = prop_node_view(target);
		PORT_RETURN_IF(!view, k_actor_priority_none); // a visible target can still have no attention rating
		vector3f velocity;
		object_root_read_velocities(target->object_index, &velocity, NULL);
		if (!(target->distance > k_stalk_minimum_distance &&
			(real)sqrt((double)(velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k)) < k_stalk_maximum_speed &&
			view->enemy_attention < k_stalk_attention_limit && target->distance <= k_stalk_maximum_distance &&
			!state->is_flying && !prop_is_marked_unreachable(actor->current_target_prop_ref_index)))
			priority = k_actor_priority_none;
	}
	else
		priority = k_actor_priority_none;
	return priority;
}

// Decides whether to continue stalking the same target, switch to melee at close range or give up.
// Once the approach starts the minimum distance no longer applies.
// The redundant test of node matches the original's code.
// @retail 0x1b81c0
short __stdcall actor_behavior_stalk_evaluate(long actor_index, s_slot *slot, bool candidate_slot)
{
	s_stalk_slot *state = (s_stalk_slot *)slot;
	short result = g_actor_behavior_result_none;

	if (state->remaining_ticks > 0)
	{
		long expected_prop_ref_index = state->prop_ref_index;
		s_actor_view *actor = actor_get(actor_index);

		if (actor->current_target_prop_ref_index == expected_prop_ref_index)
		{
			s_prop_node_view *node = prop_node_get(actor->current_target_prop_ref_index);

			if (k_stalk_melee_distance > node->distance)
				result = _behavior_melee;
			else
			{
				s_prop_view_fields *view = node ? prop_node_view(node) : NULL;
				vector3f velocity;

				object_root_read_velocities(node->object_index, &velocity, NULL);
				if (view && sqrt(length_sq3f(&velocity)) < k_stalk_maximum_speed &&
					view->enemy_attention < k_stalk_attention_limit && node->distance <= k_stalk_maximum_distance)
					result = g_actor_behavior_result_continue;
			}
		}
	}
	return result;
}

// Sets a goal near the shared target and returns true if the goal is accepted or no path update is due.
// A different target returns false. Followers stop farther away than the initiator.
// A failed attempt to set the goal marks the target unreachable and returns false.
// @retail 0x1b82d0
bool __stdcall actor_behavior_stalk_move(long actor_index, s_slot *slot, long joint_address)
{
	bool result = true;
	long expected_prop_ref_index = ((s_stalk_slot *)slot)->prop_ref_index;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->current_target_prop_ref_index != expected_prop_ref_index)
		return false;

	bool can_move = actor->can_update_path;
	if (can_move)
	{
		if (((s_stalk_slot *)slot)->joint.is_initiator)
			can_move = actor_set_prop_goal(actor_index, actor->current_target_prop_ref_index, k_stalk_leader_radius, false);
		else
			can_move = actor_set_prop_goal(actor_index, actor->current_target_prop_ref_index, k_stalk_follower_radius, false);
		if (!can_move)
		{
			prop_mark_unreachable(actor->current_target_prop_ref_index, actor_index, true);
			actor_get(actor_index)->can_update_path = can_move;
		}
		result = can_move;
	}
	return result;
}

// Returns the next clump member and saves its index in current, or returns null at the end.
PRIVATE __forceinline s_actor_view *actor_stalk_next_member(long *index, long *current)
{
	if (*index == NONE)
		return NULL;
	*current = *index;
	s_actor_view *actor = actor_get(*index);
	*index = actor->next_clump_actor_index;
	return actor;
}

// Adds the other clump members as candidates for the stalk and returns how many it added.
// Checking candidates can displace existing invitations.
// @retail 0x1b83b0
short __stdcall actor_behavior_stalk_gather_candidates(long actor_index, long joint_index, s_slot *slot, s_joint_invitation_request *request)
{
	long count = 0;
	s_actor_view *actor = actor_get(actor_index);

	request->stalk_prop_ref_index = ((s_stalk_slot *)slot)->prop_ref_index;
	if (actor->clump_index == NONE)
		goto done;
	{
		long index = clump_get_by_index(actor->clump_index)->first_actor_index;

		long other_index;
		s_actor_view *other;
		while ((other = actor_stalk_next_member(&index, &other_index)) != NULL)
		{
			if (actor != other && joint_add_candidate(joint_index, other_index, k_stalk_priority, k_joint_default_invitation_score))
				count++;
		}
	}
done:
	return (short)count;
}

// The states in which an actor may stalk. The initializer after the handler copies them into its mask at startup.
long g_actor_behavior_stalk_mask = k_combat_on_foot_mask;

s_slot_joint_action_handler g_actor_behavior_stalk =
{
	{
		{
			_behavior_stalk, _slot_action, 0, k_initial_decision_stamp, 0,
			actor_behavior_stalk_priority, actor_behavior_stalk_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, actor_behavior_stalk_release, 0, 0, 0, k_behavior_is_joint
		},
		joint_update, joint_tick, joint_update_controls
	},
	(t_slot_proc)actor_behavior_stalk_join, 0, (t_slot_release)actor_behavior_stalk_move,
	actor_behavior_stalk_tick, actor_behavior_stalk_sneak_up_crouch, (t_slot_proc4)actor_behavior_stalk_gather_candidates,
	k_stalk_minimum_participants, k_maximum_joint_participants, k_stalk_invitation_seconds, 0
};
static c_slot_mask_initializer actor_stalk_initialize_mask(g_actor_behavior_stalk.base.head.mask, g_actor_behavior_stalk_mask);

// Joins a stalk or starts one against the actor's target. Returns the joint index on success or NONE on failure.
// The actor has ten seconds to reach the target. An invited actor adopts the joint's target.
// If it does not know that object, it leaves the joint and returns NONE.
// @retail 0x1b8070
long __stdcall actor_behavior_stalk_join(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_entry_iterator iterator;
	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = _behavior_stalk;
	iterator.reference.entry_index = NONE;
	s_joint_invitation *entry;
	// The stalk slot pointer stays in a register across the invitation loop to match the original's code.
	register s_stalk_slot *state = (s_stalk_slot *)slot;
	long joint_index = NONE;
	while ((entry = joint_next_unexpired_invitation(&iterator)) != NULL)
	{
		if (joint_accept_invitation(actor_index, iterator.reference.entry_index, &state->joint))
		{
			joint_index = entry->joint_index;
			break;
		}
	}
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
		s_actor_joint_state *joint = joint_state_get(joint_index);
		// Share an object index, since prop references belong to individual actors.
		if (state->joint.is_initiator)
		{
			joint->target.object_or_leader_index = prop_node_get(actor->current_target_prop_ref_index)->object_index;
			state->prop_ref_index = actor->current_target_prop_ref_index;
		}
		else
		{
			long prop_ref_index = actor_resolve_object_prop(joint->target.object_or_leader_index, actor_index, false);
			if (prop_ref_index != NONE)
			{
				state->prop_ref_index = prop_ref_index;
				if (prop_ref_index != actor->current_target_prop_ref_index)
					actor_change_combat_focus(prop_ref_index, actor_index);
			}
			else
				goto failed;
		}
		state->remaining_ticks = real_to_long((real)g_game_time_globals->ticks_per_second * k_stalk_duration_seconds);
	}
done:
	return joint_index;
failed:
	if (joint_index != NONE)
	{
		joint_remove_participant(&state->joint);
		return NONE;
	}
	goto done;
}
