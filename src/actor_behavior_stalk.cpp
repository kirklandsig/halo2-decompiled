// @flags /O2 /Ob1 /arch:SSE /Gr
// @flags /O2 /arch:SSE /Gr
/* The stalk behavior (type 0x12): an actor sneaks up on a target that pays no attention to it, with the
   members of its clump some way behind, and attacks at close range. They act as a joint
   (ai_joint_behaviors.cpp). */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "props.h"

/* what the behavior keeps in its slot; element_index is the index of the joint */
struct s_slot_12
{
	s_slot_header header;
	bool initiated_joint;
	byte unknown0d[3];
	long element_index;
	byte unknown14[0x1c - 0x14];
	long prop_index;
	long remaining_ticks;
	byte unknown24[0x40 - 0x24];
};

short __stdcall actor_behavior_stalk_priority(long actor_index);
short __stdcall actor_behavior_stalk_evaluate(long actor_index, s_slot *slot, bool active);
long __stdcall actor_behavior_stalk_join(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_stalk_move(long actor_index, s_slot *slot, long index);
struct s_invite_data;
short __stdcall actor_behavior_stalk_invite(long actor_index, long leader_index, s_slot *slot, s_invite_data *data);
void prop_mark_unreachable(long prop_index, long actor_index, bool unknown);

/* the start of the request that joint_initiate hands to the invite callback */
struct s_invite_data
{
	long unknown0;
	long unknown4;
};

// Counts down the time left to reach the target.
// @retail 0x1b8360
void __stdcall actor_behavior_stalk_tick(long actor_index, s_slot *slot, long index)
{
	s_slot_12 *state = (s_slot_12 *)slot;

	state->remaining_ticks--;
}

// Makes the actor crouch, at rest and on the move, and aim at its target.
// @retail 0x1b8370
void __stdcall actor_behavior_stalk_sneak_up_crouch(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = 4;
	actor->aiming_direction_type = 2;
	actor->should_crouch_at_rest = true;
	actor->should_crouch_while_moving = true;
}

// Clears the joint's target when that object is deleted.
// @retail 0x1b8460
void __stdcall actor_behavior_stalk_release(long actor_index, s_slot *slot, long index)
{
	s_slot_12 *state = (s_slot_12 *)slot;
	s_actor_joint_state *element = element_502424_get(state->element_index);

	if (element->target.object_or_leader_index == index)
		element->target.object_or_leader_index = NONE;
}

void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);

bool actor_has_joint_invitation(long actor_index, short type);
long actor_resolve_object_prop(long object_index, long actor_index, bool create);
bool prop_is_marked_unreachable(long prop_index);

// Gives the priority of the first invitation about the actor's target, or about another object that the actor
// knows when its alert state is below 4; other invitations are declined. Without an invitation, a target in
// plain sight gives 3 to a member of a clump. The result is 0 unless the target is 1.6 to 15 units away,
// slower than 1, not flying, within reach and pays little attention to the actor (below 0.31).
// @retail 0x1b7e40
short __stdcall actor_behavior_stalk_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long prop_index = actor->prop_index;
	s_prop_node_view *node = NULL;
	if (prop_index != NONE)
		node = prop_node_get(prop_index);
	s_prop_node_view *target;
	short priority = 0;
	if (actor_has_joint_invitation(actor_index, 0x12))
	{
		s_slot_entry_iterator iterator;
		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = 0x12;
		iterator.reference.entry_index = NONE;
		while (joint_next_unexpired_invitation(&iterator))
		{
			short invitation_index = iterator.reference.entry_index;
			s_actor_joint_state *joint = element_502424_get(((s_slot_owner_entry *)actor)->joint_invitations[invitation_index].joint_index);
			if (node && joint->target.object_or_leader_index == node->object_index)
			{
				target = node;
				priority = *(short *)((byte *)joint + ((s_slot_owner_entry *)actor)->joint_invitations[invitation_index].participant_index * 12 + 0xa);
			}
			else
			{
				long new_prop;
				if (actor->alert_state >= 4 || (new_prop = actor_resolve_object_prop(joint->target.object_or_leader_index, actor_index, false)) == NONE)
				{
					joint_decline(actor_index, iterator.reference.entry_index);
					continue;
				}
				target = prop_node_get(new_prop);
				priority = *(short *)((byte *)joint + ((s_slot_owner_entry *)actor)->joint_invitations[invitation_index].participant_index * 12 + 0xa);
			}
			break;
		}
	}
	else if (actor->clump_object_index != NONE && node)
	{
		target = prop_node_get(prop_index);
		if (target->visibility >= 2)
			priority = 3;
	}
	if (priority > 0)
	{
		s_actor_object_observation *state = prop_state_get_from_ref((s_prop_datum *)target);
		s_prop_view_fields *view = prop_node_view(target);
		vector3f velocity;
		object_root_read_velocities(target->object_index, &velocity, NULL);
		if (!(target->distance > 1.6f && (real)sqrt((double)(velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k)) < 1.0f &&
			view->enemy_attention < 0.31 && target->distance <= 15.0f && !state->is_flying && !prop_is_marked_unreachable(actor->prop_index)))
			priority = 0;
	}
	else
		priority = 0;
	return priority;
}

// Hands over to the melee behavior (0x10) within 0.8 of the target. Otherwise goes on while there is time
// left and the target is still the same, at most 15 units away, slower than 1 and pays little attention
// (below 0.31). The needless test of node is written this way to match the original's code.
// @retail 0x1b81c0
short __stdcall actor_behavior_stalk_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_12 *state = (s_slot_12 *)slot;
	short result = g_actor_behavior_result_none;

	if (state->remaining_ticks > 0)
	{
		long expected_prop_index = state->prop_index;
		s_actor_view *actor = actor_get(actor_index);

		if (actor->prop_index == expected_prop_index)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (0.8f > node->distance)
				result = 0x10;
			else
			{
				s_prop_view_fields *view = node ? prop_node_view(node) : NULL;
				vector3f velocity;

				object_root_read_velocities(node->object_index, &velocity, NULL);
				if (view && sqrt(length_sq3f(&velocity)) < 1.0f && view->enemy_attention < 0.31 && node->distance <= 15.0f)
					result = g_actor_behavior_result_continue;
			}
		}
	}
	return result;
}

// Moves the actor to within 0.3 of its target when it started the joint, else to within 3.5. Fails when the
// target has changed, or when there is no path to it, which also marks it as unreachable.
// @retail 0x1b82d0
bool __stdcall actor_behavior_stalk_move(long actor_index, s_slot *slot, long index)
{
	bool result = true;
	long expected_prop_index = ((s_slot_12 *)slot)->prop_index;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != expected_prop_index)
		return false;

	bool can_move = actor->can_update_path;
	if (can_move)
	{
		if (((s_slot_12 *)slot)->initiated_joint)
			can_move = actor_set_prop_goal(actor_index, actor->prop_index, 0.3f, 0);
		else
			can_move = actor_set_prop_goal(actor_index, actor->prop_index, 3.5f, 0);
		if (!can_move)
		{
			prop_mark_unreachable(actor->prop_index, actor_index, true);
			actor_get(actor_index)->can_update_path = can_move;
		}
		result = can_move;
	}
	return result;
}

PRIVATE __forceinline s_actor_view *actor_stalk_next_member(long *index, long *current)
{
    if (*index == NONE)
        return NULL;
    *current = *index;
    s_actor_view *actor = actor_get(*index);
    *index = actor->next_index;
    return actor;
}

// Invites the other members of the actor's clump to the stalk and returns how many were asked.
// @retail 0x1b83b0
short __stdcall actor_behavior_stalk_invite(long actor_index, long leader_index, s_slot *slot, s_invite_data *data)
{
	long count = 0;
	s_actor_view *actor = actor_get(actor_index);

	data->unknown4 = ((s_slot_12 *)slot)->prop_index;
	if (actor->clump_object_index == NONE)
		goto done;
	{
		long index = element_502420_get(actor->clump_object_index)->first_actor_index;

		long other_index;
		s_actor_view *other;
		while ((other = actor_stalk_next_member(&index, &other_index)) != NULL)
		{
			if (actor != other && joint_add_candidate(leader_index, other_index, 3, 1.0f))
				count++;
		}
	}
done:
	return (short)count;
}

/* The actor states in which the behavior may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for
   an actor on foot, driving or riding along. It is copied into the handler at start-up. */
long g_actor_behavior_stalk_mask = 0x780;

s_slot_handler_2x g_actor_behavior_stalk =
{
	{
		{
			0x12, 2, 0, -2, 0,
			actor_behavior_stalk_priority, actor_behavior_stalk_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, actor_behavior_stalk_release, 0, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)actor_behavior_stalk_join, 0, (t_slot_release)actor_behavior_stalk_move, actor_behavior_stalk_tick, actor_behavior_stalk_sneak_up_crouch, (t_slot_proc4)actor_behavior_stalk_invite,
	1, 10, 1.0f, 0
};
static c_slot_mask_initializer actor_stalk_initialize_mask(g_actor_behavior_stalk.base.head.mask, g_actor_behavior_stalk_mask);

void joint_remove_participant(s_joint_behavior_state *behavior);
void actor_change_combat_focus(long prop_index, long actor_index);

// Accepts an invitation to stalk or starts a joint about the actor's target, with ten seconds to reach it,
// and returns the index of the joint. An invited actor makes the joint's target its own; when it does not
// know that object, it leaves the joint again.
// @retail 0x1b8070
long __stdcall actor_behavior_stalk_join(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    s_slot_entry_iterator iterator;
    iterator.actor_index = actor_index;
    iterator.reference.block_or_type = 0x12;
    iterator.reference.entry_index = NONE;
    s_slot_memory_entry *entry;
    register s_slot_12 *state = (s_slot_12 *)slot;
    long joint_index = NONE;
    while ((entry = joint_next_unexpired_invitation(&iterator)) != NULL)
    {
        if (joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
        {
            joint_index = entry->joint_index;
            break;
        }
    }
    if (joint_index == NONE)
    {
        long candidate = joint_create(actor_index);
        if (candidate != NONE)
        {
            state->initiated_joint = true;
            state->element_index = candidate;
        }
        joint_index = candidate;
    }
    if (joint_index != NONE)
    {
        s_actor_joint_state *element = element_502424_get(joint_index);
        if (state->initiated_joint)
        {
            element->target.object_or_leader_index = prop_node_get(actor->prop_index)->object_index;
            state->prop_index = actor->prop_index;
        }
        else
        {
            long prop_index = actor_resolve_object_prop(element->target.object_or_leader_index, actor_index, false);
            if (prop_index != NONE)
            {
                state->prop_index = prop_index;
                if (prop_index != actor->prop_index)
                    actor_change_combat_focus(prop_index, actor_index);
            }
            else
                goto failed;
        }
        state->remaining_ticks = real_to_long((real)g_game_time_globals->ticks_per_second * 10.0f);
    }
done:
    return joint_index;
failed:
    if (joint_index != NONE)
    {
        joint_remove_participant((s_joint_behavior_state *)slot);
        return NONE;
    }
    goto done;
}
