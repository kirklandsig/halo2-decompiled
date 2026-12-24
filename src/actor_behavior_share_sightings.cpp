// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "data_array.h"

/* slot type 0x25 */

struct s_slot_25
{
	s_slot_header header;
	bool unknown0c;
	byte unknown0d[3];
	long element_index;
	byte unknown14[0x1c - 0x14];
	short unknown1c;
	byte unknown1e[0x40 - 0x1e];
};

/* where a prop was seen (0x18 bytes) */
struct s_prop_sighting
{
	short unknown0;
	byte unknown2[2];
	dword unknown4[5];
};

/* the prop's view as slot type 0x25 reads it */
struct s_prop_view_25
{
	byte unknown00[0xc];
	long unknown0c;
	byte unknown10[0x70 - 0x10];
	s_prop_sighting unknown70;
	byte unknown88[0x94 - 0x88];
	vector3f unknown94;
};

struct s_joint_participant_25
{
	long actor_index;
	short status;
	short priority;
	real score;
};

/* an element of g_joint_states (a joint) as slot type 0x25 uses it */
struct s_shared_sighting_joint
{
	short salt;
	short state;
	s_joint_participant_25 participants[10];
	byte unknown7c[0x80 - 0x7c];
	bool unknown80;
	bool unknown81;
	byte unknown82[2];
	long object_index;
	long unknown88;
	short unknown8c;
	byte unknown8e[2];
	real unknown90;
	s_prop_sighting unknown94;
	real unknownac;
	vector3f unknownb0;
};

short __stdcall actor_behavior_share_sightings_evaluate(long actor_index, s_slot *slot, bool active);
long __stdcall actor_behavior_share_sightings_join(long actor_index, s_slot *slot);
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);

static __forceinline long real_to_long(real value);

// runs the slot 0x25 handler: it looks for the joint the actor's prop belongs to,
// joins the slot's entries to it (declining the ones that do not match), allocates a
// joint when there is none, and gives the slot a random number of frames.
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
			iterator.reference.unknown2 = 0x25;
			iterator.reference.unknown0 = NONE;
			for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
			{
				long current_reference = *(long *)&iterator.reference;
				if (joint_index == NONE && element_502424_get(entry->unknown4)->target.unknown4 == node->object_index &&
					joint_accept_invitation(actor_index, current_reference, (s_joint_behavior_state *)slot))
				{
					joint_index = entry->unknown4;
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
					((s_slot_25 *)slot)->unknown0c = true;
					((s_slot_25 *)slot)->element_index = allocated_index;
				}
				joint_index = allocated_index;
			}

			if (joint_index != NONE)
			{
				s_shared_sighting_joint *element = (s_shared_sighting_joint *)element_502424_get(joint_index);

				if (((s_slot_25 *)slot)->unknown0c)
				{
					element->unknown80 = false;
					element->unknown81 = false;
					element->unknown8c = 0;
					element->object_index = node->object_index;
					element->unknown90 = -1.0f;
					element->unknownac = -1.0f;
				}
				else if (clump_can_announce_search(node->unknown08, actor_index, actor->unknown07c))
				{
					ai_dialogue_request_actor_line(0x4e, actor_index, NULL, node->object_index, NONE);
				}

				if (element->unknown90 == -1.0f || (real)view->unknown0c > element->unknown90)
				{
					element->unknown90 = (real)view->unknown0c;
					element->unknown94 = view->unknown70;
				}
				if (length_sq3f(&view->unknown94) > 0.0f)
				{
					if (element->unknownac == -1.0f || (real)view->unknown0c > element->unknownac)
					{
						element->unknownac = (real)view->unknown0c;
						element->unknownb0 = view->unknown94;
					}
				}
				real draw_in_unit_range = random_next_real(&g_random_seeds->unknown0, __FILE__, __LINE__);
				real draw_per_frame = draw_in_unit_range * 3.0f;
				long value = real_to_long(draw_per_frame * g_game_time_globals->field_2_3);
				((s_slot_25 *)slot)->unknown1c = (short)value;
			}
		}
	}
	return joint_index;
}
short __stdcall actor_behavior_share_sightings_invite(long actor_index, long leader_index, long a, long b);
short actor_behavior_find_level(long owner_index, short type);

/* the state of slot type 0x22 another actor has */
struct s_slot_22
{
	s_slot_header header;
	byte unknown0c[0x18 - 0xc];
	long prop_index;
	byte unknown1c[0x40 - 0x1c];
};

/* the elements of g_props (0xc4 bytes) as slot type 0x25 reads them */
struct s_prop_search_callout_view
{
	byte unknown00[0x33];
	bool unknown33;
	byte unknown34[0xc4 - 0x34];
};

inline s_prop_search_callout_view *prop_get_search_callout_view(long index)
{
	return (s_prop_search_callout_view *)(g_props->data + (index & 0xffff) * sizeof(s_prop_search_callout_view));
}

// Waits for invited actors or a timeout and copies the latest group report to the actor when done.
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
	else if (joint->unknown80)
	{
		if (--state->unknown1c <= 0)
			finished = true;
	}
	else if (joint->unknown88 < g_game_time_globals->game_time)
	{
		bool found = false;

		joint->unknown88 = g_game_time_globals->game_time;
		for (short i = 0; i < 10; i++)
		{
			s_joint_participant_25 *participant = &joint->participants[i];

			if (participant->actor_index != NONE && participant->status == 0)
			{
				s_actor_view *other = (s_actor_view *)record_pool_lookup(g_actors, participant->actor_index);

				if (other && other->unknown221 && actor->unknown009)
				{
					found = true;
					break;
				}
			}
		}
		if (!found)
		{
			s_prop_view_25 *view = (s_prop_view_25 *)prop_node_view(node);

			if (view && view->unknown70.unknown0 == 0 && clump_can_announce_search(node->unknown08, actor_index, actor->unknown07c))
			{
				s_prop_search_callout_view *element = prop_get_search_callout_view(node->unknown08);

				if (!element->unknown33)
					element->unknown33 = ai_dialogue_request_actor_line(0x4f, actor_index, NULL, joint->object_index, NONE);
			}
			finished = true;
		}
		else
		{
			if (joint->unknown8c > 10 * g_game_time_globals->field_2_3)
				finished = true;
			else
			{
				joint->unknown8c++;
				if (joint->state == 1 && !joint->unknown81 &&
					clump_can_announce_search(node->unknown08, actor_index, actor->unknown07c) &&
					ai_dialogue_request_actor_line(0x4d, actor_index, NULL, joint->object_index, NONE))
				{
					joint->unknown81 = true;
				}
			}
		}
	}

	if (finished)
	{
		result = g_actor_behavior_result_none;
		joint->unknown80 = true;
		if (actor->prop_index != NONE)
		{
			s_prop_view_25 *view = (s_prop_view_25 *)prop_node_view(node);

			if (view)
			{
				if (joint->unknown90 != -1.0f)
					view->unknown70 = joint->unknown94;
				if (joint->unknownac != -1.0f)
					view->unknown94 = joint->unknownb0;
			}
		}
	}
	return result;
}

/* invites the clump members whose slot 0x22 is at the actor's prop */
// @retail 0x1b6740
short __stdcall actor_behavior_share_sightings_invite(long actor_index, long leader_index, long a, long b)
{
	long count = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unknown07c != NONE && actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_clump_member_iterator iterator;
		s_actor_view *other;

		iterator.next_index = element_502420_get(actor->unknown07c)->first_actor_index;
		iterator.index = NONE;
		while ((other = element_502420_member_next(&iterator)) != 0)
		{
			long other_index = iterator.index;

			if (other != actor && other->unknown221)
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
// Requests that the actor hold fire while sharing target information.
// @retail 0x1b6880
void __stdcall actor_behavior_share_sightings_control(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	actor_get(actor_index)->unknown4a1 = true;
}

// Clears the shared target when the corresponding object goes away.
// @retail 0x1b68b0
void __stdcall actor_behavior_share_sightings_release(long actor_index, s_slot *slot, long index)
{
	s_slot_25 *state = (s_slot_25 *)slot;
	s_actor_joint_state *element = element_502424_get(state->element_index);

	if (element->target.unknown4 == index)
		element->target.unknown4 = NONE;
}

// Clears the shared target on a location reset if the sighting refers to a specific point.
// @retail 0x1b68f0
void __stdcall actor_behavior_share_sightings_reset(long actor_index, s_slot *slot)
{
	s_slot_25 *state = (s_slot_25 *)slot;
	s_actor_joint_state *element = element_502424_get(state->element_index);

	if (element->target.unknown14 == 1)
		element->target.unknown4 = NONE;
}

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
