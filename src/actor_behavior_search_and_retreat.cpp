// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"

/* slot group 0x1b and the slot tests 0x44, 0x43, 0x3d, 0x40, 0x3c, 0x41,
   0x3e, 0x3f, 0x4a and 0x39 */

struct s_slot_1b
{
	s_slot_header header;
	bool unknown0c;
	byte unknown0d[3];
	long element_index;
	byte unknown14[0x1c - 0x14];
	real unknown1c;
	short unknown20;
	byte unknown22[0x24 - 0x22];
	long unknown24;
	short unknown28;
	short unknown2a;
	byte unknown2c[0x40 - 0x2c];
};

/* the block of the actor's character tag actor_get_character_search_settings returns */
struct s_character_search_settings
{
	byte unknown00[4];
	real unknown04;
	real unknown08;
	real unknown0c;
	real unknown10;
	real unknown14;
};

/* a joint (an element of g_joint_states) as slot group 0x1b reads it */
struct s_joint_participant_1b
{
	long actor_index;
	short status;
	short priority;
	real score;
};

struct s_joint_1b
{
	short salt;
	short state;
	s_joint_participant_1b participants[10];
	short participant_count;
	byte unknown7e[2];
	long unknown80;
	short unknown84;
	short unknown86;
	long prop_index;
	bool unknown8c;
	byte unknown8d[0xbc - 0x8d];
};
typedef char assert_s_joint_1b_size[(sizeof(s_joint_1b) == 0xbc) ? 1 : -1];

point3f *object_get_world_position(long object_index, point3f *result);

/* the state the slot tests fill in for slot type 0x38 */
struct s_slot_38
{
	s_slot_header header;
	bool unknown0c;
	byte unknown0d[3];
	long unknown10;
	short unknown14;
	byte unknown16[0x40 - 0x16];
};

short __stdcall actor_behavior_joint_search_priority(long actor_index);
short __stdcall actor_behavior_joint_search_evaluate(long actor_index, s_slot *slot, bool active);
long __stdcall actor_behavior_joint_search_join(long actor_index, s_slot *slot);
/* what slot group 0x1b's release callback gets */
struct s_joint_search_exit_view
{
	byte unknown00[0x88];
	long unknown88;
	bool unknown8c;
};

void __stdcall actor_behavior_joint_search_leave(long actor_index, s_slot *slot, s_joint_search_exit_view *group);
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);
short __stdcall actor_behavior_joint_search_choose(long actor_index, short level, long a, long b);
short __stdcall actor_behavior_joint_search_invite(long actor_index, long leader_index, long a, long b);
short __stdcall actor_behavior_retreat_outmatched_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_retreat_pressure_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_retreat_shield_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_retreat_proximity_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_retreat_leader_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_retreat_casualty_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_retreat_rally_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_retreat_priority(long actor_index);
short __stdcall actor_behavior_retreat_grenade_trigger(long actor_index, s_slot *slot);

/* the block of the actor's character tag actor_get_character_retreat_settings returns */
struct s_character_retreat_settings
{
	byte unknown00[4];
	real unknown4;
	real unknown08;
	real unknown0c;
	real unknown10;
	byte unknown14[0x2c - 0x14];
	real unknown2c;
	real unknown30;
	real unknown34;
};

void *actor_get_character_retreat_settings(long actor_index);
void *actor_get_character_search_settings(long actor_index);
short actor_behavior_choose_sequential(long actor_index, long a, short level);

#pragma inline_depth(0)
/* 3 when the actor's prop view is of type 5 or a slot group 0x1b joint of
   the actor targets the prop's object, else 0 */
// @retail 0x1b4680
short __stdcall actor_behavior_joint_search_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));

	if (actor->unknown225 || actor->unknown223)
		result = 0;
	else if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = (s_prop_node_view *)(g_prop_references->data + (actor->prop_index & 0xffff) * sizeof(s_prop_node_view));
		s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)node);
		bool found = false;

		if (view && !view->unknown68 && actor_get_character_search_settings(actor_index))
		{
			if (view->unknown00 == 5)
				found = true;
			else
			{
				s_slot_entry_iterator iterator;
				s_slot_memory_entry *entry;

				iterator.actor_index = actor_index;
				iterator.reference.unknown2 = 0x1b;
				iterator.reference.unknown0 = NONE;
				for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
				{
					s_actor_joint_state *joint = (s_actor_joint_state *)(g_joint_states->data + (entry->unknown4 & 0xffff) * sizeof(s_actor_joint_state));

					if (joint->target.unknown8 != NONE && ((s_prop_node_view *)(g_prop_references->data + (joint->target.unknown8 & 0xffff) * sizeof(s_prop_node_view)))->object_index == node->object_index)
					{
						found = true;
						break;
					}
				}
			}
		}
		if (found)
			result = 3;
	}
	return result;
}
#pragma inline_depth()

long actor_resolve_object_prop(long object_index, long actor_index, bool create);
bool __stdcall actor_update_object_knowledge(long actor_index, long object_index, long type, long prop_ref_argument,
	long reference_actor_index, long reference_index);

/* joins the slot group 0x1b joint the actor was invited to about its prop,
   or starts one, then sets the slot's timers; retail calls the random range
   (0x259d0) and the prop view (0x25d740) here instead of inlining them */
// @retail 0x1b47b0
long __stdcall actor_behavior_joint_search_join(long actor_index, s_slot *slot)
{
	long element_index = NONE;
	s_slot_1b *state = (s_slot_1b *)slot;
	s_actor_view *actor = actor_get(actor_index);
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);

	if (actor->prop_index != NONE && character)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_slot_entry_iterator iterator;
		s_slot_memory_entry *entry;

		iterator.actor_index = actor_index;
		iterator.reference.unknown2 = 0x1b;
		iterator.reference.unknown0 = NONE;
		for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
		{
			s_actor_joint_state *element = element_502424_get(entry->unknown4);

			if (element->target.unknown8 != NONE && prop_node_get(element->target.unknown8)->object_index == node->object_index &&
				joint_accept_invitation(actor_index, iterator.reference.unknown0, (s_joint_behavior_state *)slot))
			{
				element_index = entry->unknown4;
				break;
			}
		}
		if (element_index == NONE)
		{
			long created = joint_create(actor_index);

			if (created != NONE)
			{
				state->unknown0c = true;
				state->element_index = created;
			}
			element_index = created;
		}
		if (element_index != NONE)
		{
			s_joint_1b *joint = (s_joint_1b *)element_502424_get(element_index);

			if (state->unknown0c)
			{
#pragma inline_depth(0)
				real first = random_real_between(&g_random_seeds->unknown0, NULL, 0, character->unknown04, character->unknown08);
				real second = random_real_between(&g_random_seeds->unknown0, NULL, 0, character->unknown0c, character->unknown10);
#pragma inline_depth()

				state->unknown1c = (real)g_game_time_globals->game_time;
				state->unknown28 = (short)real_to_long(g_game_time_globals->field_2_3 * first);
				state->unknown2a = (short)real_to_long(g_game_time_globals->field_2_3 * second);
				joint->unknown80 = (long)state->unknown1c;
				joint->unknown84 = state->unknown28;
				joint->unknown86 = state->unknown2a;
				joint->prop_index = actor->prop_index;
				joint->unknown8c = false;
			}
			else
			{
				state->unknown1c = (real)joint->unknown80;
				state->unknown28 = joint->unknown84;
				state->unknown2a = joint->unknown86;

				s_prop_state_view *node_state = prop_node_state(node);
#pragma inline_depth(0)
				s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)node);
#pragma inline_depth()
				long target_index = joint->prop_index;

				if (target_index != NONE)
				{
					s_prop_node_view *target = prop_node_get(target_index);
					s_prop_state_view *target_state = prop_node_state(target);

					if (target_state->unknown00 > node_state->unknown00)
					{
						actor_update_object_knowledge(actor_index, node->object_index, NONE, actor->prop_index, target->unknown04, target_index);
						if (view)
						{
							s_prop_view_fields *target_view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)target);

							if (target_view)
								view->unknown18 = target_view->unknown18;
						}
						goto done;
					}
					if (target_state->unknown00 >= node_state->unknown00)
						goto done;
				}

				for (short i = 0; i < 10; i++)
				{
					long other_index = joint->participants[i].actor_index;

					if (other_index != NONE && joint->participants[i].status == 3)
					{
						long other_prop = actor_resolve_object_prop(node->object_index, other_index, false);

						if (other_prop != NONE)
						{
							actor_update_object_knowledge(other_index, node->object_index, NONE, other_prop, actor_index, actor->prop_index);
							if (view && view->unknown10 != NONE)
							{
								s_prop_view_fields *other_view = prop_view_fields_get(other_prop);

								if (other_view)
									other_view->unknown18 = view->unknown18;
							}
						}
					}
				}
				joint->prop_index = actor->prop_index;
			}
done:
			real seconds = (slot_random() + 1.0f) * 2.0f;
			state->unknown20 = (short)real_to_long(g_game_time_globals->field_2_3 * seconds);
			state->unknown24 = actor->prop_index;
		}
	}
	return element_index;
}

// Ends the search at its time limit or sooner if the target has strayed too far from its recorded position.
// @retail 0x1b4bd0
short __stdcall actor_behavior_joint_search_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_1b *state = (s_slot_1b *)slot;
	short result = g_actor_behavior_result_continue;
	real elapsed = (real)g_game_time_globals->game_time - state->unknown1c;
	s_actor_view *actor = actor_get(actor_index);
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);
	long prop_index = actor->prop_index;

	bool far = true;

	if (prop_index != NONE && character && !(elapsed > (real)state->unknown2a))
	{
		far = false;
		if (elapsed > (real)state->unknown28)
		{
			s_prop_node_view *node = prop_node_get(prop_index);
			point3f position;

			object_get_world_position(node->object_index, &position);
			if (distance3d(&prop_node_state(node)->position, &position) > character->unknown14)
				far = true;
		}
	}
	if (far)
		result = g_actor_behavior_result_none;

	if (result == g_actor_behavior_result_continue && state->unknown20 > 0 && prop_index != NONE)
	{
		if (--state->unknown20 == 0)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (clump_can_announce_search(node->unknown08, actor_index, actor->unknown07c))
				ai_dialogue_request_actor_line(0x2a, actor_index, NULL, node->object_index, NONE);
		}
	}
	return result;
}

#pragma inline_depth(0)
// Picks the next search action and restarts the sequence when the target view requests it.
// @retail 0x1b4d10
short __stdcall actor_behavior_joint_search_choose(long actor_index, short level, long a, long b)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));

	actor->unknown41c = 3;
	actor->unknown420 = 2;
	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_by_index(actor->prop_index);

		if (view->unknown6d)
		{
			view->unknown6d = false;
			actor->slots[level].unknown4 = NONE;
		}
		result = actor_behavior_choose_sequential(actor_index, a, level);
	}
	return result;
}
#pragma inline_depth()

static inline s_actor_view *actor_search_next_clump_member(long &next, long &current)
{
	s_actor_view *member = 0;
	if (next != NONE)
	{
		member = actor_get(next);
		current = next;
		next = member->next_index;
	}
	return member;
}

// Invites the other members of the clump to search and returns the number invited.
// @retail 0x1b4e70
short __stdcall actor_behavior_joint_search_invite(long actor_index, long leader_index, long a, long b)
{
	s_actor_view *actor = actor_get(actor_index);
	long count = 0;

	if (actor->unknown07c != NONE)
	{
		long index = element_502420_get(actor->unknown07c)->first_actor_index;

		s_actor_view *other;
		long other_index;
		while ((other = actor_search_next_clump_member(index, other_index)) != 0)
		{
			if (actor != other && joint_add_candidate(leader_index, other_index, 3, 1.0f))
				count++;
		}
	}
	return (short)count;
}

// Clears the removed target reference from both the actor and its search group.
// @retail 0x1b4f10
void __stdcall actor_behavior_joint_search_release(long actor_index, s_slot *slot, long index)
{
	s_slot_1b *state = (s_slot_1b *)slot;

	if (state->unknown24 == index)
		state->unknown24 = NONE;
	if (state->element_index != NONE)
	{
		s_actor_joint_state *element = element_502424_get(state->element_index);

		if (element->target.unknown8 == index)
			element->target.unknown8 = NONE;
	}
}

// Requests retreat when the combat update reports an overheated weapon.
// @retail 0x1b4f60
short __stdcall actor_behavior_retreat_overheat_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_get(actor_index)->unknown6fc & 1)
		result = 0x38;
	return result;
}

// Requests retreat from the recorded source of a sudden threat while the reaction is active.
// @retail 0x1b4f90
short __stdcall actor_behavior_retreat_surprise_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->unknown3b0 > 0 && actor->unknown3b4 != NONE)
	{
		s_slot_38 *state = (s_slot_38 *)slot;

		state->unknown10 = actor->unknown3b4;
		state->unknown14 = NONE;
		state->unknown0c = true;
		result = 0x38;
	}
	return result;
}

PRIVATE __forceinline word actor_retreat_check_pressure(s_slot *arg_0, long arg_1)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(arg_1);
	s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(arg_1);

	if (actor->prop_index != NONE && character && actor->unknown3d8 >= character->unknown0c)
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[0x38];

		if (handler->unknown8 == g_actor_behavior_decision_stamp || (handler->mask & g_actor_behavior_state_mask) != g_actor_behavior_state_mask ||
			(((byte *)g_actor_behavior_allowed_types)[0x38 >> 3] & (1 << (0x38 & 7))) == 0)
		{
			return result;
		}

		s_slot_38 *state = (s_slot_38 *)arg_0;

		state->unknown10 = actor->prop_index;
		state->unknown14 = 0x3d;
		state->unknown0c = true;
		return 0x38;
	}
	return result;
}

// Tests whether the current threat level warrants retreating from the target.
// @retail 0x1b50e0
short __stdcall actor_behavior_retreat_pressure_trigger(long actor_index, s_slot *slot)
{
	return (short)actor_retreat_check_pressure(slot, actor_index);
}

// Requests retreat when shield vitality falls to the character threshold or below.
// @retail 0x1b5180
short __stdcall actor_behavior_retreat_shield_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

	if (character && character->unknown4 >= actor->unknown2d4)
	{
		s_slot_38 *state = (s_slot_38 *)slot;

		state->unknown10 = actor->prop_index;
		state->unknown14 = 0x41;
		state->unknown0c = true;
		result = 0x38;
	}
	return result;
}

// Requests retreat from a visible target inside the distance set by the character.
// @retail 0x1b51f0
short __stdcall actor_behavior_retreat_proximity_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

	if (character)
	{
		long prop_index = actor->prop_index;

		if (prop_index != NONE && !actor->unknown223)
		{
			s_prop_node_view *node = prop_node_get(prop_index);

			if (node->unknown24 >= 1 && node->unknown24 <= 2 && character->unknown10 > node->unknown28)
			{
				s_slot_38 *state = (s_slot_38 *)slot;

				state->unknown10 = prop_index;
				state->unknown14 = 0x40;
				state->unknown0c = true;
				result = 0x38;
			}
		}
	}
	return result;
}

/* the actor types (actor_props.cpp): a name, then the type that leads
   this one */
struct s_actor_type_definition
{
	char const *name;
	short unknown4;
	short leader_type;
};

extern s_actor_type_definition *g_actor_types_table[];

/* unless a clump member is of the type that leads the actor's type */
PRIVATE __forceinline real actor_retreat_random_fraction(void)
{
    s_random_globals *local_0 = g_random_seeds;
    dword *local_1 = &local_0->unknown0;
    *local_1 = 1664525 * *local_1 + 1013904223;
    return (real)(*local_1 >> 16) * (1.f / 65535.f);
}

// Rolls for retreat after a leader dies if no member of the leader type remains in the clump.
// @retail 0x1b52a0
short __stdcall actor_behavior_retreat_leader_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_type_definition *type = g_actor_types_table[actor->unknown004];
	short result = 0x38;
	long index = element_502420_get(actor->unknown07c)->first_actor_index;

	s_actor_view *other;
	long other_index;
	while ((other = actor_search_next_clump_member(index, other_index)) != 0)
	{
		if (other->unknown004 == type->leader_type)
		{
			result = g_actor_behavior_result_none;
			goto done;
		}
	}

	if (result != g_actor_behavior_result_none)
	{
		s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

		bool accepted = true;
		if (character)
			accepted = character->unknown2c > actor_retreat_random_fraction();
		if (accepted)
		{
			s_slot_38 *state = (s_slot_38 *)slot;

			state->unknown10 = actor->prop_index;
			state->unknown14 = 0x3f;
			state->unknown0c = true;
		}
		else
			result = g_actor_behavior_result_none;
	}
done:
	return result;
}

// Rolls for retreat when a nearby peer dies and uses a separate chance for losses within two seconds.
// @retail 0x1b53a0
short __stdcall actor_behavior_retreat_casualty_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0x38;

	if (result != g_actor_behavior_result_none)
	{
		real chance = 1.0f;
		s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

		if (character)
		{
			if (g_game_time_globals->game_time - actor->unknown2fc < 2 * g_game_time_globals->field_2_3)
				chance = character->unknown34;
			else
				chance = character->unknown30;
		}
		if (!(chance > slot_random()))
			result = g_actor_behavior_result_none;
	}
	actor->unknown2fc = g_game_time_globals->game_time;
	return result;
}

// Blocks further retreat and requests a rally when the actor needs to flee but cannot start the escape.
// @retail 0x1b5470
short __stdcall actor_behavior_retreat_rally_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_behavior_retreat_priority(actor_index) >= 3 && g_actor_behavior_handler_table[0x3a]->unknown8 == g_actor_behavior_decision_stamp)
	{
		actor_get(actor_index)->unknown222 = true;
		result = 0x46;
	}
	return result;
}

/* the children of slot group 0x1b */
s_slot_child g_actor_behavior_joint_search_child_table[6] =
{
	{0x20, 0, -2, {0}, -1.0f, 0, 0},
	{0x1f, 0, 7, {0}, 1.0f, 0, 0},
	{0x1d, 0, NONE, {0}, 0.0f, 0, 0},
	{0x1c, 0, NONE, {0}, 0.0f, 0, 0},
	{0x1e, 0, NONE, {0}, 0.0f, 0, 0},
	{5, 0, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_joint_search_mask = 0x7fc;

// retail sets mask at start-up (0x377ba0) from the constant at 0x46f7d0
s_slot_handler_1x g_actor_behavior_joint_search =
{
	{
		{
			0x1b, 1, 0, -2, 0,
			actor_behavior_joint_search_priority, actor_behavior_joint_search_evaluate, joint_initiate_b, joint_leave, NONE, {0},
			0, actor_behavior_joint_search_release, 0, 0, 0, 0, 1
		},
		joint_choose_behavior, 6, g_actor_behavior_joint_search_child_table
	},
	(t_slot_proc)actor_behavior_joint_search_join, (t_slot_release)actor_behavior_joint_search_leave, (t_slot_proc4)actor_behavior_joint_search_choose, (t_slot_proc4)actor_behavior_joint_search_invite,
	1, 10, 50.0f
};
static c_slot_mask_initializer initialize_mask_47e3c8(g_actor_behavior_joint_search.base.head.mask, g_actor_behavior_joint_search_mask);

long g_actor_behavior_retreat_overheat_trigger_mask = 0x780;

// retail sets mask at start-up (0x377bb0) from the constant at 0x46f7d4
s_slot_handler_0 g_actor_behavior_retreat_overheat =
{
	0x44, 0, 0, -2, 0, actor_behavior_retreat_overheat_trigger
};
static c_slot_mask_initializer initialize_mask_47e42c(g_actor_behavior_retreat_overheat.mask, g_actor_behavior_retreat_overheat_trigger_mask);

s_slot_handler_0 g_actor_behavior_retreat_surprise =
{
	0x43, 0, 0x7ff, -2, 0, actor_behavior_retreat_surprise_trigger
};

long g_actor_behavior_retreat_outmatched_trigger_mask = 0xff0;

// retail sets mask at start-up (0x377bc0) from the constant at 0x46f7d8
s_slot_handler_0 g_actor_behavior_retreat_outmatched =
{
	0x3d, 0, 0, -2, 0, actor_behavior_retreat_outmatched_trigger
};
static c_slot_mask_initializer initialize_mask_47e454(g_actor_behavior_retreat_outmatched.mask, g_actor_behavior_retreat_outmatched_trigger_mask);

long g_actor_behavior_retreat_pressure_trigger_mask = 0xff0;

// retail sets mask at start-up (0x377bd0) from the constant at 0x46f7dc
s_slot_handler_0 g_actor_behavior_retreat_pressure =
{
	0x40, 0, 0, -2, 0, actor_behavior_retreat_pressure_trigger
};
static c_slot_mask_initializer initialize_mask_47e468(g_actor_behavior_retreat_pressure.mask, g_actor_behavior_retreat_pressure_trigger_mask);

long g_actor_behavior_retreat_shield_trigger_mask = 0xff0;

// retail sets mask at start-up (0x377be0) from the constant at 0x46f7e0
s_slot_handler_0 g_actor_behavior_retreat_shield =
{
	0x3c, 0, 0, -2, 0, actor_behavior_retreat_shield_trigger
};
static c_slot_mask_initializer initialize_mask_47e47c(g_actor_behavior_retreat_shield.mask, g_actor_behavior_retreat_shield_trigger_mask);

long g_actor_behavior_retreat_proximity_trigger_mask = 0xff0;

// retail sets mask at start-up (0x377bf0) from the constant at 0x46f7e4
s_slot_handler_0 g_actor_behavior_retreat_proximity =
{
	0x41, 0, 0, -2, 0, actor_behavior_retreat_proximity_trigger
};
static c_slot_mask_initializer initialize_mask_47e490(g_actor_behavior_retreat_proximity.mask, g_actor_behavior_retreat_proximity_trigger_mask);

s_slot_handler_0 g_actor_behavior_retreat_leader =
{
	0x3e, 0, 0x7ff, -2, 0, actor_behavior_retreat_leader_trigger
};

s_slot_handler_0 g_actor_behavior_retreat_casualty =
{
	0x3f, 0, 0x7ff, -2, 0, actor_behavior_retreat_casualty_trigger
};

long g_actor_behavior_retreat_rally_trigger_mask = 0xff0;

// retail sets mask at start-up (0x377c00) from the constant at 0x46f7e8
s_slot_handler_0 g_actor_behavior_retreat_rally =
{
	0x4a, 0, 0, -2, 0, actor_behavior_retreat_rally_trigger
};
static c_slot_mask_initializer initialize_mask_47e4cc(g_actor_behavior_retreat_rally.mask, g_actor_behavior_retreat_rally_trigger_mask);

s_slot_handler_0 g_actor_behavior_retreat_grenade =
{
	0x39, 0, NONE, -2, 0, actor_behavior_retreat_grenade_trigger
};

// Marks the search complete, allows one closing callout and clears the shared target if this actor owns it.
// @retail 0x1b4d90
void __stdcall actor_behavior_joint_search_leave(long actor_index, s_slot *slot, s_joint_search_exit_view *group)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view)
		{
			view->unknown68 = true;
			if (node->unknown27 < 2 && !group->unknown8c &&
				clump_can_announce_search(node->unknown08, actor_index, actor->unknown07c))
			{
				ai_dialogue_request_actor_line(0x34, actor_index, NULL, node->object_index, NONE);
				group->unknown8c = true;
			}
		}
	}

	if (group->unknown88 != NONE && prop_node_get(group->unknown88)->unknown04 == actor_index)
		group->unknown88 = NONE;
}

// Requests retreat when a stronger target appears to be looking at the actor.
// @retail 0x1b4fe0
short __stdcall actor_behavior_retreat_outmatched_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_index));

		if (view)
		{
			s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

			if (character && character->unknown08 > 0.0f && view->unknown60 >= character->unknown08 && view->unknown54 >= 0.8f)
			{
				s_slot_handler *handler = g_actor_behavior_handler_table[0x38];

				if (handler->unknown8 != g_actor_behavior_decision_stamp && (handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
					(((byte *)g_actor_behavior_allowed_types)[0x38 >> 3] & (1 << (0x38 & 7))) != 0)
				{
					s_slot_38 *state = (s_slot_38 *)slot;

					state->unknown10 = actor->prop_index;
					state->unknown14 = 0x3e;
					state->unknown0c = true;
					result = 0x38;
				}
			}
		}
	}

	return result;
}


real vector3f_normalize_get_length(vector3f *vector);
real random_draw_fraction(dword *seed);
void *actor_get_current_grenade_settings(long actor_index);
bool actor_plan_grenade_throw(long actor_index, s_path_node_position const *point, long target_index, bool unknown);

// Tries to throw a grenade between the actor and its threat after checking range, cooldown and chance.
// @retail 0x1b54d0
short __stdcall actor_behavior_retreat_grenade_trigger(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    if (actor->unknown344 != NONE)
    {
        byte *entry = (byte *)actor_get_current_grenade_settings(actor_index);
        s_prop_node_view *node = prop_node_get(actor->unknown344);
        if (g_ai_shared_state->unknown340 && entry && *(short *)(entry + 6) != NONE &&
            *(signed char *)((byte *)node + 0x27) >= 1 && node->unknown28 > *(real *)(entry + 0x18) &&
            *(short *)((byte *)actor + 0x7c4) <= 0 &&
            (*(long *)((byte *)actor + 0x7c8) == NONE ||
             (g_game_time_globals->game_time - *(long *)((byte *)actor + 0x7c8)) * g_game_time_globals->rate >= *(real *)(entry + 0x28)))
        {
            byte *character = (byte *)actor_get_character_retreat_settings(actor_index);
            if (random_draw_fraction(&g_random_seeds->unknown0) < *(real *)(character + 0x40) && actor->unknown07c != NONE)
            {
                s_prop_state_view *state = (s_prop_state_view *)prop_state_get_from_ref((s_prop_datum *)node);
                vector3f direction;
                vector3d_from_points3d(&actor->position, (point3f *)((byte *)state + 4), &direction);
                real distance = vector3f_normalize_get_length(&direction);
                if (distance > 0.0f)
                {
                    if (distance > *(real *)(entry + 0x18) * 2.0f)
                        distance *= 0.5f;
                    else
                        distance = *(real *)(entry + 0x18);
                    s_path_node_position point;
                    point.point.x = actor->position.x + direction.i * distance;
                    point.point.y = actor->position.y + direction.j * distance;
                    point.point.z = actor->position.z + direction.k * distance;
                    point.output_index = NONE;
                    actor_plan_grenade_throw(actor_index, &point, NONE, false);
                }
            }
        }
    }
    return g_actor_behavior_result_none;
}
