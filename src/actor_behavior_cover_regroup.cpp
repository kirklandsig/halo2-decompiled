// @flags /O2 /arch:SSE /Gr
/* The cover regroup behavior (type 0x36): two or three allies whose time in cover is almost over wait for
   each other before they leave it. They act as a joint, whose leader invites the others
   (ai_joint_behaviors.cpp). */
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"

short __stdcall actor_behavior_cover_regroup_evaluate(long actor_index, s_slot *slot, bool active);
long __stdcall actor_behavior_cover_regroup_join(long actor_index, s_slot *slot);
short __stdcall actor_behavior_cover_regroup_invite(long actor_index, long leader_index, long a, long b);
short actor_cover_get_remaining_ticks(long actor_index);

/* The actor checks whether its target attacked recently. */
struct s_prop_view_36
{
	byte unknown00[0x2a];
	bool is_recent_attacker;
};

/* The slot stores the joint index in element_index. */
struct s_slot_36
{
	s_slot_header header;
	bool is_awaiting_replies;
	byte unknown0d[3];
	long element_index;
	byte unknown14[0x1c - 0x14];
	short regroup_wait_ticks;
	byte unknown1e[0x40 - 0x1e];
};

/* Status in g_joint_states is 0 for invited, 1 for withdrawn, 2 for declined or 3 for accepted. */
struct s_joint_participant_36
{
	long actor_index;
	short status;
	short priority;
	real score;
};

struct s_joint_36
{
	short salt;
	short state;
	s_joint_participant_36 participants[10];
	short participant_count;
	byte unknown7e[0xbc - 0x7e];
};

void joint_reject_participant(long joint_index, short participant_index);
bool actor_ally_is_leaving_cover(long actor_index, long other_index, real *distance, short *ticks);

PRIVATE __forceinline real point3f_distance(point3f const *source_point, point3f const *target_point)
{
	vector3f v;

	vector3d_from_points3d(source_point, target_point, &v);
	return (real)sqrt(v.k * v.k + v.j * v.j + v.i * v.i);
}

// Returns true if the ally is less than 4 units away and has less than 4 seconds left in cover.
// The optional outputs give the actual distance and the ticks left, or 0x7fff ticks if out of range
// or without a cover timer. An ally ready to regroup has zero ticks left.
// @retail 0x1be9e0
bool actor_ally_is_leaving_cover(long actor_index, long other_index, real *distance, short *ticks)
{
	bool result = false;
	short slot_ticks = 0x7fff;
	s_actor_view *actor = actor_get(actor_index);
	s_actor_view *other = actor_get(other_index);

	real magnitude = point3f_distance(&actor->position, &other->position);

	if (magnitude < 4.0f)
	{
		slot_ticks = actor_cover_get_remaining_ticks(other_index);
		if (slot_ticks * g_game_time_globals->rate < 4.0f)
			result = true;
	}
	if (distance)
		*distance = magnitude;
	if (ticks)
		*ticks = slot_ticks;
	return result;
}

// Joins the first group it can and declines later invitations. If none succeeds, it tries to form a
// group. Returns the joint index or NONE.
// @retail 0x1bead0
long __stdcall actor_behavior_cover_regroup_join(long actor_index, s_slot *slot)
{
	s_slot_36 *state = (s_slot_36 *)slot;
	long result = NONE;
	s_slot_entry_iterator iterator;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = 0x36;
	iterator.reference.entry_index = NONE;
	for (s_slot_memory_entry *entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
	{
		if (result == NONE)
		{
			if (joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
				result = entry->joint_index;
		}
		else
		{
			joint_decline(actor_index, iterator.reference.entry_index);
		}
	}
	if (result == NONE)
	{
		long element_index = joint_create(actor_index);

		if (element_index != NONE)
		{
			state->is_awaiting_replies = true;
			state->element_index = element_index;
		}
		result = element_index;
	}
	return result;
}

static __forceinline long real_to_long(real value);

/* Stops if the target is missing, visible or a recent attacker. Here accepted counts eligible invitees
   still deciding, and declined counts those who accepted, including the leader. Once no replies are
   pending, the actor starts a final 1.5-second wait. */
// @retail 0x1beb70
short __stdcall actor_behavior_cover_regroup_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_36 *state = (s_slot_36 *)slot;
	s_joint_36 *joint = (s_joint_36 *)element_502424_get(state->element_index);
	short accepted = 0;
	s_actor_view *actor = actor_get(actor_index);
	/* Written this way to match the original's code. */
	bool waiting = false;

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_tracking_view *view = prop_view_get_from_node((s_prop_node *)node);

		if (node->visibility < 1 && (!view || !((s_prop_view_36 *)view)->is_recent_attacker))
		{
			if (state->regroup_wait_ticks > 0)
			{
				if (--state->regroup_wait_ticks <= 0)
					return g_actor_behavior_result_none;
			}
			else
			{
				short declined = 0;
				short i;

				for (i = 0; i < 10; i++)
				{
					s_joint_participant_36 *participant = &joint->participants[i];

					if (participant->actor_index != NONE)
					{
						if (participant->status == 0)
						{
							if (actor_ally_is_leaving_cover(actor_index, participant->actor_index, NULL, NULL))
								accepted++;
							else
								joint_reject_participant(state->element_index, i);
						}
						else if (participant->status == 3)
						{
							declined++;
						}
					}
				}

				if (accepted == 0)
				{
					short result = g_actor_behavior_result_continue;
					real seconds = g_game_time_globals->ticks_per_second * 1.5f;
					long ticks;

					ticks = real_to_long(seconds);
					state->regroup_wait_ticks = (short)ticks;
					if (declined > 1)
						ai_dialogue_request_actor_line(0x86, actor_index, NULL, NONE, NONE);
					return result;
				}

				short participants = joint->participant_count + accepted;

				if (participants < 2)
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

// Makes candidates of the clump members near the actor that leave cover soon and returns their number. The
// nearest and soonest get the highest score.
// @retail 0x1bee40
short __stdcall actor_behavior_cover_regroup_invite(long actor_index, long leader_index, long a, long b)
{
	s_actor_view *actor = actor_get(actor_index);
	long count = 0;

	if (actor->clump_object_index != NONE)
	{
		s_clump_member_iterator iterator;
		iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
		s_actor_view *other;
		while ((other = element_502420_member_next(&iterator)) != NULL)
		{
			real distance;
			short ticks;
			if (other != actor && actor_ally_is_leaving_cover(actor_index, iterator.index, &distance, &ticks) &&
				joint_add_candidate(leader_index, iterator.index, 3, 1.0f / (distance * 10.0f + (real)ticks)))
			{
				count++;
			}
		}
	}
	return (short)count;
}

// Keeps the weapon lowered. The actor aims at its target while there is a clear line to its last known
// position and that is not checked yet; otherwise it looks at the last of the other actors in the joint.
// @retail 0x1bed40
void __stdcall actor_behavior_cover_regroup_control(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	s_actor_view *actor = actor_get(actor_index);
#if GAME_BUILD
	// The original has no such test and reads outside the prop array when the actor has no target. On a PC
	// that memory is not always mapped, and the game would crash.
	if (actor->prop_index == NONE)
	{
		actor->aiming_mode = 3;
		actor->aiming_direction_type = 2;
		actor->wants_weapon_lowered = true;
		return;
	}
#endif
	s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_index));

	if (view->last_position_sight <= 0 && !view->is_last_position_checked)
	{
		actor->aiming_mode = 3;
		actor->aiming_direction_type = 2;
		actor->wants_weapon_lowered = true;
		return;
	}

	long target = NONE;
	short i;

	for (i = 0; i < 10; i++)
	{
		long other_index = list->entries[i].actor_index;

		if (other_index != NONE && other_index != actor_index)
			target = actor_get(other_index)->unit_index;
	}
	if (target != NONE)
	{
		actor->looking_mode = 2;
		actor->looking_direction_type = 6;
		actor->looking_target.object_index = target;
		actor->unknown444 = NONE;
	}
	actor->wants_weapon_lowered = true;
}

/* The actor states in which the behavior may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for
   an actor on foot, driving or riding along. It is copied into the handler at start-up. */
long g_actor_behavior_cover_regroup_mask = 0x7f8;

s_slot_handler_2x g_actor_behavior_cover_regroup =
{
	{
		{
			0x36, 2, 0, -2, 0,
			actor_behavior_priority_high, actor_behavior_cover_regroup_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, 0, 0, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)actor_behavior_cover_regroup_join, 0, (t_slot_release)slot_release_true, slot_release_nothing, actor_behavior_cover_regroup_control, (t_slot_proc4)actor_behavior_cover_regroup_invite,
	2, 3, 4.0f, 0
};
static c_slot_mask_initializer actor_cover_regroup_initialize_mask(g_actor_behavior_cover_regroup.base.head.mask, g_actor_behavior_cover_regroup_mask);
