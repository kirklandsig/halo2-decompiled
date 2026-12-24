// @flags /O2 /arch:SSE /Gr
/* The share sightings behavior (type 0x25): actors that search for the same target wait for each other in a
   joint and leave it with the newest sighting and search direction that any of them had. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "data_array.h"

/* what the behavior keeps in its slot; element_index is the index of the joint */
struct s_slot_25
{
	s_slot_header header;
	bool is_initiator;
	byte unknown0d[3];
	long element_index;
	byte unknown14[0x1c - 0x14];
	short exit_delay_ticks;
	byte unknown1e[0x40 - 0x1e];
};

/* where to search for a prop: mode 0 near its last known position, mode 1 at a chosen point */
struct s_prop_sighting
{
	short search_mode;
	byte unknown2[2];
	dword unknown4[5];
};

/* the part of a prop's tracking view that this behavior reads */
struct s_prop_view_25
{
	byte unknown00[0xc];
	long last_detection_time;
	byte unknown10[0x70 - 0x10];
	s_prop_sighting search_target;
	byte unknown88[0x94 - 0x88];
	vector3f search_direction;
};

struct s_joint_participant_25
{
	long actor_index;
	short status;
	short priority;
	real score;
};

/* A joint (an element of g_joint_states) as this behavior uses it. A participant with status 0 has not
   answered its invitation yet. Each time stays at -1 until its sighting or direction has a valid time. */
struct s_shared_sighting_joint
{
	short salt;
	short state;
	s_joint_participant_25 participants[10];
	byte unknown7c[0x80 - 0x7c];
	bool is_exchange_complete;
	bool has_announced_wait;
	byte unknown82[2];
	long object_index;
	long last_invitation_check_time;
	short invitation_wait_ticks;
	byte unknown8e[2];
	real last_detection_time;
	s_prop_sighting search_target;
	real search_direction_time;
	vector3f search_direction;
};

short __stdcall actor_behavior_share_sightings_evaluate(long actor_index, s_slot *slot, bool active);
long __stdcall actor_behavior_share_sightings_join(long actor_index, s_slot *slot);
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);

static __forceinline long real_to_long(real value);

// Accepts the first invitation about the actor's target and declines the others, or starts a joint when there
// is none, and returns the index of the joint. What the actor knows goes into the joint where it is newer.
// The actor draws up to three seconds that it stays after the exchange is complete.
// @retail 0x1b6120
long __stdcall actor_behavior_share_sightings_join(long actor_index, s_slot *slot)
{
	long joint_index = NONE;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node;

	if (actor->prop_index != NONE)
	{
		node = prop_node_get(actor->prop_index);
		s_prop_view_25 *view = (s_prop_view_25 *)prop_node_view(node);

		if (view)
		{
			s_slot_entry_iterator iterator;
			s_slot_memory_entry *entry;

			iterator.actor_index = actor_index;
			iterator.reference.block_or_type = 0x25;
			iterator.reference.entry_index = NONE;
			for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
			{
				long current_reference = *(long *)&iterator.reference;
				if (joint_index == NONE && element_502424_get(entry->joint_index)->target.partner_or_object_index == node->object_index &&
					joint_accept_invitation(actor_index, current_reference, (s_joint_behavior_state *)slot))
				{
					joint_index = entry->joint_index;
				}
				else
				{
					joint_decline(actor_index, current_reference);
				}
			}

			if (joint_index == NONE)
			{
				long allocated_index = joint_create(actor_index);
				if (allocated_index != NONE)
				{
					((s_slot_25 *)slot)->is_initiator = true;
					((s_slot_25 *)slot)->element_index = allocated_index;
				}
				joint_index = allocated_index;
			}

			if (joint_index != NONE)
			{
				s_shared_sighting_joint *element = (s_shared_sighting_joint *)element_502424_get(joint_index);

				if (((s_slot_25 *)slot)->is_initiator)
				{
					element->is_exchange_complete = false;
					element->has_announced_wait = false;
					element->invitation_wait_ticks = 0;
					element->object_index = node->object_index;
					element->last_detection_time = -1.0f;
					element->search_direction_time = -1.0f;
				}
				else if (clump_can_announce_search(node->prop_index, actor_index, actor->clump_object_index))
				{
					ai_dialogue_request_actor_line(0x4e, actor_index, NULL, node->object_index, NONE);
				}

				if (element->last_detection_time == -1.0f || (real)view->last_detection_time > element->last_detection_time)
				{
					element->last_detection_time = (real)view->last_detection_time;
					element->search_target = view->search_target;
				}
				if (length_sq3f(&view->search_direction) > 0.0f)
				{
					if (element->search_direction_time == -1.0f || (real)view->last_detection_time > element->search_direction_time)
					{
						element->search_direction_time = (real)view->last_detection_time;
						element->search_direction = view->search_direction;
					}
				}
				real draw_in_unit_range = random_next_real(&g_random_seeds->deterministic_seed, __FILE__, __LINE__);
				real draw_per_frame = draw_in_unit_range * 3.0f;
				long value = real_to_long(draw_per_frame * g_game_time_globals->ticks_per_second);
				((s_slot_25 *)slot)->exit_delay_ticks = (short)value;
			}
		}
	}
	return joint_index;
}

short __stdcall actor_behavior_share_sightings_invite(long actor_index, long leader_index, long a, long b);
short actor_behavior_find_level(long owner_index, short type);

/* what the target search group (type 0x22) of another actor keeps in its slot */
struct s_slot_22
{
	s_slot_header header;
	byte unknown0c[0x18 - 0xc];
	long prop_index;
	byte unknown1c[0x40 - 0x1c];
};

/* the part of a prop (an element of g_props) that this behavior uses */
struct s_prop_search_callout_view
{
	byte unknown00[0x33];
	bool has_announced_search;
	byte unknown34[0xc4 - 0x34];
};

inline s_prop_search_callout_view *prop_get_search_callout_view(long index)
{
	return (s_prop_search_callout_view *)(g_props->data + (index & 0xffff) * sizeof(s_prop_search_callout_view));
}

// Waits while this actor receives updates and an invitee able to share has yet to answer. The wait ends
// once the counter exceeds ten seconds. Each actor copies the latest sighting and nonzero direction on
// exit. The actor that ends the exchange skips its exit delay, and a missing target ends all waits.
// @retail 0x1b6450
short __stdcall actor_behavior_share_sightings_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(actor->prop_index);
	s_slot_25 *state = (s_slot_25 *)slot;
	s_shared_sighting_joint *joint = (s_shared_sighting_joint *)element_502424_get(state->element_index);

	bool finished = false;

	if (joint->object_index == NONE)
		finished = true;
	else if (joint->is_exchange_complete)
	{
		if (--state->exit_delay_ticks <= 0)
			finished = true;
	}
	else if (joint->last_invitation_check_time < g_game_time_globals->game_time)
	{
		bool found = false;

		joint->last_invitation_check_time = g_game_time_globals->game_time;
		for (short i = 0; i < 10; i++)
		{
			s_joint_participant_25 *participant = &joint->participants[i];

			if (participant->actor_index != NONE && participant->status == 0)
			{
				s_actor_view *other = (s_actor_view *)record_pool_lookup(g_actors, participant->actor_index);

				if (other && other->can_share_sightings && actor->receives_updates)
				{
					found = true;
					break;
				}
			}
		}
		if (!found)
		{
			s_prop_view_25 *view = (s_prop_view_25 *)prop_node_view(node);

			if (view && view->search_target.search_mode == 0 && clump_can_announce_search(node->prop_index, actor_index, actor->clump_object_index))
			{
				s_prop_search_callout_view *element = prop_get_search_callout_view(node->prop_index);

				if (!element->has_announced_search)
					element->has_announced_search = ai_dialogue_request_actor_line(0x4f, actor_index, NULL, joint->object_index, NONE);
			}
			finished = true;
		}
		else
		{
			if (joint->invitation_wait_ticks > 10 * g_game_time_globals->ticks_per_second)
				finished = true;
			else
			{
				joint->invitation_wait_ticks++;
				if (joint->state == 1 && !joint->has_announced_wait &&
					clump_can_announce_search(node->prop_index, actor_index, actor->clump_object_index) &&
					ai_dialogue_request_actor_line(0x4d, actor_index, NULL, joint->object_index, NONE))
				{
					joint->has_announced_wait = true;
				}
			}
		}
	}

	if (finished)
	{
		result = g_actor_behavior_result_none;
		joint->is_exchange_complete = true;
		if (actor->prop_index != NONE)
		{
			s_prop_view_25 *view = (s_prop_view_25 *)prop_node_view(node);

			if (view)
			{
				if (joint->last_detection_time != -1.0f)
					view->search_target = joint->search_target;
				if (joint->search_direction_time != -1.0f)
					view->search_direction = joint->search_direction;
			}
		}
	}
	return result;
}

// Counts clump members added as candidates for an invitation. They must be able to share sightings
// and be searching for the same object in group 0x22.
// @retail 0x1b6740
short __stdcall actor_behavior_share_sightings_invite(long actor_index, long leader_index, long a, long b)
{
	long count = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_object_index != NONE && actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_clump_member_iterator iterator;
		s_actor_view *other;

		iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
		iterator.index = NONE;
		while ((other = element_502420_member_next(&iterator)) != 0)
		{
			long other_index = iterator.index;

			if (other != actor && other->can_share_sightings)
			{
				short slot_index = actor_behavior_find_level(other_index, 0x22);

				if (slot_index != NONE)
				{
					s_slot_22 *state = (s_slot_22 *)&other->slots[slot_index];

					if (state->prop_index != NONE)
					{
						s_prop_node_view *other_node = (s_prop_node_view *)record_pool_lookup(g_prop_references, state->prop_index);

						if (other_node && node->object_index == other_node->object_index &&
							joint_add_candidate(leader_index, other_index, 3, 1.0f))
						{
							count++;
						}
					}
				}
			}
		}
	}
	return (short)count;
}

// Has the actor lower its weapon while it waits.
// @retail 0x1b6880
void __stdcall actor_behavior_share_sightings_control(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	actor_get(actor_index)->wants_weapon_lowered = true;
}

// Clears the shared target when that object is deleted.
// @retail 0x1b68b0
void __stdcall actor_behavior_share_sightings_release(long actor_index, s_slot *slot, long index)
{
	s_slot_25 *state = (s_slot_25 *)slot;
	s_actor_joint_state *element = element_502424_get(state->element_index);

	if (element->target.partner_or_object_index == index)
		element->target.partner_or_object_index = NONE;
}

// Clears the shared target when the locations stored for the current level geometry are cleared, if the joint
// searches at a chosen point.
// @retail 0x1b68f0
void __stdcall actor_behavior_share_sightings_reset(long actor_index, s_slot *slot)
{
	s_slot_25 *state = (s_slot_25 *)slot;
	s_actor_joint_state *element = element_502424_get(state->element_index);

	if (element->target.sighting_type == 1)
		element->target.partner_or_object_index = NONE;
}

/* a joint of two to ten actors, whose invitations expire after 150 seconds */
s_slot_handler_2x g_actor_behavior_share_sightings =
{
	{
		{
			0x25, 2, 0, -2, 0,
			actor_behavior_priority_high, actor_behavior_share_sightings_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, actor_behavior_share_sightings_release, actor_behavior_share_sightings_reset, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)actor_behavior_share_sightings_join, 0, 0, 0, actor_behavior_share_sightings_control, (t_slot_proc4)actor_behavior_share_sightings_invite,
	2, 10, 150.0f, 0
};
