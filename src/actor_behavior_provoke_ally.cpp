// @flags /O2 /arch:SSE /Gr
/* The provoke ally behavior (type 0x7f), which two actors of a clump perform together. The first, of behavior
   class 2, walks up to one of class 0; that one turns to it and gestures, and the first then retreats. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "ai_object_iterators.h"

/* The behavior's state with its slot header. following is set for the first actor. */
struct s_slot_7f_state
{
	s_slot_header header;
	bool following;
	byte unknown0d[3];
	long joint_index;
	byte unknown14[0x40 - 0x14];
};

/* The part of an actor that holds the position of its head. */
struct s_actor_7f_view
{
	byte unknown000[0x22c];
	point3f head_position;
};

/* The part of a clump that holds the time at which this behavior last started or ended there. */
struct s_clump_7f_view
{
	byte unknown00[0x4c];
	long time;
};

/* The first byte of the joint target's prop_index records whether the gesture request succeeded. */
struct s_joint_7f_view
{
	byte unknown00[0x88];
	bool started;
};

/* The request for retreat (type 0x3a) names the actor to flee and sets the timer in ticks. */
struct s_slot_3a_request
{
	s_slot_header header;
	short timer;
	byte unknown0e[0x1c - 0xe];
	long target_index;
	bool has_retreat_target;
};

short g_actor_behavior_provoke_ally_done = -1;
short g_actor_behavior_provoke_ally_continue = -2;

real vector3f_normalize_get_length(vector3f *v);
real normalize2d(point2f *v);
bool actor_has_joint_invitation(long actor_index, short type);
bool __stdcall actor_hold_position(long actor_index);

short __stdcall actor_behavior_provoke_ally_priority(long actor_index);
short __stdcall actor_behavior_provoke_ally_evaluate(long actor_index, s_slot *slot, s_slot *next);
void __stdcall actor_behavior_provoke_ally_forget_actor(long actor_index, s_slot *slot, long index);
long __stdcall actor_behavior_provoke_ally_create_joint(long actor_index, s_slot *slot);
void __stdcall actor_behavior_provoke_ally_leave_joint(long actor_index, s_slot *slot, long index);
bool __stdcall actor_behavior_provoke_ally_update_joint(long actor_index, s_slot *slot, s_actor_joint_state *joint);
void __stdcall actor_behavior_provoke_ally_face_partner(long actor_index, s_slot *slot, s_slot_target_list *list);
short __stdcall actor_behavior_provoke_ally_invite_partner(long actor_index, long joint_index, s_slot *slot, long unknown);

long g_actor_behavior_provoke_ally_mask = 0x402;

// The mask stays zero until g_actor_behavior_provoke_ally_mask is copied in at start-up.
s_slot_handler_2x g_actor_behavior_provoke_ally =
{
	{
		{
			0x7f, 2, 0, -2, 0,
			actor_behavior_provoke_ally_priority, (t_slot_evaluate)actor_behavior_provoke_ally_evaluate, joint_initiate, joint_leave, NONE, {0},
			actor_behavior_provoke_ally_forget_actor, 0, 0, 0, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)actor_behavior_provoke_ally_create_joint, actor_behavior_provoke_ally_leave_joint, (t_slot_release)actor_behavior_provoke_ally_update_joint, 0, actor_behavior_provoke_ally_face_partner, (t_slot_proc4)actor_behavior_provoke_ally_invite_partner,
	2, 2, 1.0f, 0
};
static c_slot_mask_initializer actor_provoke_ally_initialize_mask(g_actor_behavior_provoke_ally.base.head.mask, g_actor_behavior_provoke_ally_mask);

PRIVATE __forceinline s_actor_view *actor_record_get_inlined(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
}

PRIVATE __forceinline s_clump_7f_view *clump_get_joint_view(long clump_index)
{
	return (s_clump_7f_view *)(g_clumps->data + (clump_index & 0xffff) * sizeof(s_actor_clump));
}

// Class 2 gets priority 3 if the clump has no recorded start or end time or more than 30 seconds
// have passed since that time. Other classes get priority 3 on invitation.
// @retail 0x257630
short __stdcall actor_behavior_provoke_ally_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_record_get_inlined(actor_index);

	if (actor->clump_object_index != NONE)
	{
		s_clump_7f_view *clump = clump_get_joint_view(actor->clump_object_index);

		if (actor->behavior_class == 2)
		{
			if (clump->time == NONE || (g_game_time_globals->game_time - clump->time) * g_game_time_globals->rate > 30.f)
			{
				result = 3;
			}
		}
		else if (actor_has_joint_invitation(actor_index, 0x7f))
		{
			result = 3;
		}
	}
	return result;
}

bool actor_request_animation(long actor_index, long animation, long const *target);

// Once the second actor faces the first and its gesture request succeeds, the first actor requests
// a retreat with a three-second timer. The retreat can still end early if no position is found.
// @retail 0x2576c0
short __stdcall actor_behavior_provoke_ally_evaluate(long actor_index, s_slot *slot, s_slot *next)
{
	short result = g_actor_behavior_provoke_ally_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_slot_7f_state *state = (s_slot_7f_state *)slot;
	s_actor_joint_state *joint = element_502424_get(state->joint_index);
	long leader_index = joint->target.object_or_leader_index;

	if (leader_index == NONE)
	{
		result = g_actor_behavior_provoke_ally_done;
		goto done;
	}
	long target_index = joint->target.partner_or_object_index;
	if (target_index == NONE)
	{
		result = g_actor_behavior_provoke_ally_done;
		goto done;
	}

	if (state->following)
	{
		if (((s_joint_7f_view *)joint)->started)
		{
			s_slot_3a_request *request = (s_slot_3a_request *)next;
			long timer = g_game_time_globals->ticks_per_second * 3;

			request->has_retreat_target = true;
			request->target_index = target_index;
			request->timer = (short)timer;
			result = 0x3a;
			goto done;
		}
	}
	else
	{
		point3f *leader_position = &actor_get(leader_index)->position;
		point2f direction;

		direction.x = leader_position->x - actor->position.x;
		direction.y = leader_position->y - actor->position.y;
		normalize2d(&direction);
		if (direction.y * actor->forward.j + direction.x * actor->forward.i > 0.8 &&
			actor_request_animation(actor_index, 0x700002c, (long const *)&direction))
		{
			((s_joint_7f_view *)joint)->started = true;
			result = g_actor_behavior_provoke_ally_done;
			goto done;
		}
	}
done:
	return result;
}

struct s_joint_partner_iterator
{
	long index;
	long next;
};

static __forceinline s_actor_view *actor_provoke_next_member(s_joint_partner_iterator *iterator)
{
	s_actor_view *result = NULL;
	long index = iterator->next;

	if (index != NONE)
	{
		result = actor_get(index);
		iterator->index = index;
		iterator->next = result->next_index;
	}
	return result;
}

// Starts a joint with the nearest actor of the other class within one unit, or accepts an invitation.
// @retail 0x257870
long __stdcall actor_behavior_provoke_ally_create_joint(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;

	if (actor->behavior_class == 2)
	{
		if (actor->clump_object_index != NONE)
		{
			s_actor_clump *clump = element_502420_get(actor->clump_object_index);
			real best_distance = 3.4028235e38f;
			long best_index = NONE;
			s_joint_partner_iterator iterator;
			s_actor_view *other;

			iterator.next = clump->first_actor_index;
			while ((other = actor_provoke_next_member(&iterator)) != NULL)
			{
				if (other != actor && other->behavior_class == 0)
				{
					vector3f delta;
					real distance;

					vector3d_from_points3d(&actor->position, &other->position, &delta);
					distance = (real)sqrt(delta.j * delta.j + delta.i * delta.i + delta.k * delta.k);
					if (distance < 1.f && distance < best_distance)
					{
						best_distance = distance;
						best_index = iterator.index;
					}
				}
			}

			if (best_index != NONE)
			{
				long joint_index = joint_create(actor_index);

				if (joint_index != NONE)
				{
					s_slot_7f_state *state = (s_slot_7f_state *)slot;
					s_actor_joint_state *joint;

					state->following = true;
					state->joint_index = joint_index;
					joint = element_502424_get(joint_index);
					joint->target.partner_or_object_index = best_index;
					joint->target.object_or_leader_index = actor_index;
					((s_clump_7f_view *)clump)->time = g_game_time_globals->game_time;
				}
				result = joint_index;
			}
		}
	}
	else if (actor->behavior_class == 0)
	{
		s_slot_entry_iterator iterator;

		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = 0x7f;
		iterator.reference.entry_index = NONE;
		for (s_slot_memory_entry *entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
		{
			if (joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
			{
				result = entry->joint_index;
				break;
			}
		}
	}
	return result;
}

// Notes in the clump when the joint ended.
// @retail 0x257a40
void __stdcall actor_behavior_provoke_ally_leave_joint(long actor_index, s_slot *slot, long index)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_object_index != NONE)
	{
		((s_clump_7f_view *)element_502420_get(actor->clump_object_index))->time = g_game_time_globals->game_time;
	}
}

// Moves the first actor to its partner while the partner holds its position; false when either is gone.
// @retail 0x257a90
bool __stdcall actor_behavior_provoke_ally_update_joint(long actor_index, s_slot *slot, s_actor_joint_state *joint)
{
	bool result = true;

	if (joint->target.object_or_leader_index == NONE || joint->target.partner_or_object_index == NONE)
	{
		result = false;
	}
	else if (((s_slot_7f_state *)slot)->following)
	{
		if (actor_get(actor_index)->can_update_path)
		{
			s_actor_view *leader = (s_actor_view *)record_pool_lookup(g_actors, joint->target.partner_or_object_index);

			if (leader)
			{
				actor_update_path_location(joint->target.partner_or_object_index);
				result = actor_set_point_goal(actor_index, &leader->location.point, leader->location.sector_index, NONE, false);
			}
			else
			{
				result = false;
			}
		}
	}
	else
	{
		s_actor_view *leader = (s_actor_view *)record_pool_lookup(g_actors, joint->target.object_or_leader_index);

		actor_hold_position(actor_index);
		if (!leader)
		{
			result = false;
		}
	}
	return result;
}

// Aims along the direction from the actor's head to its partner's head.
// @retail 0x257b60
void __stdcall actor_behavior_provoke_ally_face_partner(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	s_slot_7f_state *state = (s_slot_7f_state *)slot;
	s_actor_view *actor = actor_get(actor_index);
	s_actor_joint_state *joint = (s_actor_joint_state *)list;
	long target_index = state->following ? joint->target.partner_or_object_index : joint->target.object_or_leader_index;
	s_actor_7f_view *target = (s_actor_7f_view *)datum_get_inlined(g_actors, target_index);

	if (target)
	{
		vector3f direction;

		direction.i = target->head_position.x - ((s_actor_7f_view *)actor)->head_position.x;
		direction.j = target->head_position.y - ((s_actor_7f_view *)actor)->head_position.y;
		direction.k = target->head_position.z - ((s_actor_7f_view *)actor)->head_position.z;
		vector3f_normalize_get_length(&direction);
		actor->aiming_mode = 3;
		actor->aiming_direction_type = 4;
		actor->aiming_target.vector = direction;
	}
}

// Invites the chosen partner to the joint and returns how many were invited.
// @retail 0x257c60
short __stdcall actor_behavior_provoke_ally_invite_partner(long actor_index, long joint_index, s_slot *slot, long unknown)
{
	s_actor_joint_state *joint = element_502424_get(joint_index);
	short result = 0;

	if (joint_add_candidate(joint_index, joint->target.partner_or_object_index, 3, 1.0f))
	{
		result = 1;
	}
	return result;
}

// Clears both actors of the joint when one of them is the given index.
// @retail 0x257cb0
void __stdcall actor_behavior_provoke_ally_forget_actor(long actor_index, s_slot *slot, long index)
{
	s_slot_7f_state *state = (s_slot_7f_state *)slot;
	s_actor_joint_state *joint = element_502424_get(state->joint_index);

	if (joint->target.object_or_leader_index == index || joint->target.partner_or_object_index == index)
	{
		joint->target.object_or_leader_index = NONE;
		joint->target.partner_or_object_index = NONE;
	}
}
