// @flags /O2 /arch:SSE /Gr
/* The joint search group (type 0x1b), in which actors that lost the same target search for it together, and
   the triggers that make an actor retreat (types 0x3c to 0x41, 0x43 and 0x44). Two more triggers act during a
   retreat: one throws a grenade (0x39), the other rallies when the actor cannot get away (0x4a). */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"

/* what the joint search keeps in its slot; element_index is the index of the joint */
struct s_slot_1b
{
	s_slot_header header;
	bool is_initiator;
	byte unknown0d[3];
	long element_index;
	byte unknown14[0x1c - 0x14];
	real search_start_time;
	short callout_delay_ticks;
	byte unknown22[0x24 - 0x22];
	long saved_prop_index;
	short distance_grace_ticks;
	short search_limit_ticks;
	byte unknown2c[0x40 - 0x2c];
};

/* the start of a character's search settings, with times in seconds */
struct s_character_search_settings
{
	byte unknown00[4];
	real minimum_grace_time;
	real maximum_grace_time;
	real minimum_search_time;
	real maximum_search_time;
	real maximum_target_displacement;
};

/* A joint (an element of g_joint_states) as the search uses it. A participant with status 3 has accepted.
   prop_index belongs to the actor with the newest sighting of the target. */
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
	long search_start_time;
	short distance_grace_ticks;
	short search_limit_ticks;
	long prop_index;
	bool has_requested_closing_line;
	byte unknown8d[0xbc - 0x8d];
};
typedef char assert_s_joint_1b_size[(sizeof(s_joint_1b) == 0xbc) ? 1 : -1];

point3f *object_get_world_position(long object_index, point3f *result);

/* the slot of the retreat group (type 0x38), which the triggers fill in for it */
struct s_slot_38
{
	s_slot_header header;
	bool has_retreat_request;
	byte unknown0d[3];
	long threat_prop_index;
	short callout_type;
	byte unknown16[0x40 - 0x16];
};

short __stdcall actor_behavior_joint_search_priority(long actor_index);
short __stdcall actor_behavior_joint_search_evaluate(long actor_index, s_slot *slot, bool active);
long __stdcall actor_behavior_joint_search_join(long actor_index, s_slot *slot);

/* the joint (s_joint_1b) as actor_behavior_joint_search_leave reads it */
struct s_joint_search_exit_view
{
	byte unknown00[0x88];
	long prop_index;
	bool has_requested_closing_line;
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

/* the start of a character's retreat settings; the chances go from 0 to 1 */
struct s_character_retreat_settings
{
	byte unknown00[4];
	real shield_threshold;
	real strength_gap_threshold;
	real threat_threshold;
	real proximity_threshold;
	byte unknown14[0x2c - 0x14];
	real leader_loss_chance;
	real peer_loss_chance;
	real repeated_loss_chance;
};

void *actor_get_character_retreat_settings(long actor_index);
void *actor_get_character_search_settings(long actor_index);
short actor_behavior_choose_sequential(long actor_index, long a, short level);

/* Inlining is off here to match the original's code. */
#pragma inline_depth(0)
// Gives priority 3 when the actor has only just lost sight of its target (threat level 5) or is invited to a
// joint search for it. An actor that pursues aggressively or closes in on its target does not search, nor
// does one whose search for this target is finished.
// @retail 0x1b4680
short __stdcall actor_behavior_joint_search_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));

	if (actor->is_pursuing_aggressively || actor->is_close_approach_enabled)
		result = 0;
	else if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = (s_prop_node_view *)(g_prop_references->data + (actor->prop_index & 0xffff) * sizeof(s_prop_node_view));
		s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)node);
		bool found = false;

		if (view && !view->is_joint_search_finished && actor_get_character_search_settings(actor_index))
		{
			if (view->threat_level == 5)
				found = true;
			else
			{
				s_slot_entry_iterator iterator;
				s_slot_memory_entry *entry;

				iterator.actor_index = actor_index;
				iterator.reference.block_or_type = 0x1b;
				iterator.reference.entry_index = NONE;
				for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
				{
					s_actor_joint_state *joint = (s_actor_joint_state *)(g_joint_states->data + (entry->joint_index & 0xffff) * sizeof(s_actor_joint_state));

					if (joint->target.prop_index != NONE && ((s_prop_node_view *)(g_prop_references->data + (joint->target.prop_index & 0xffff) * sizeof(s_prop_node_view)))->object_index == node->object_index)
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

// Joins the search for the same target that the actor was invited to, or starts one, and returns the index of
// the joint. The first actor draws the times of the search and the others take them over. When an actor
// joins, the older sighting of the target is brought up to date from the newer one, on either side. Some
// calls are kept out of line to match the original's code.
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
		iterator.reference.block_or_type = 0x1b;
		iterator.reference.entry_index = NONE;
		for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
		{
			s_actor_joint_state *element = element_502424_get(entry->joint_index);

			if (element->target.prop_index != NONE && prop_node_get(element->target.prop_index)->object_index == node->object_index &&
				joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
			{
				element_index = entry->joint_index;
				break;
			}
		}
		if (element_index == NONE)
		{
			long created = joint_create(actor_index);

			if (created != NONE)
			{
				state->is_initiator = true;
				state->element_index = created;
			}
			element_index = created;
		}
		if (element_index != NONE)
		{
			s_joint_1b *joint = (s_joint_1b *)element_502424_get(element_index);

			if (state->is_initiator)
			{
#pragma inline_depth(0)
				real first = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, character->minimum_grace_time, character->maximum_grace_time);
				real second = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, character->minimum_search_time, character->maximum_search_time);
#pragma inline_depth()

				state->search_start_time = (real)g_game_time_globals->game_time;
				state->distance_grace_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * first);
				state->search_limit_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * second);
				joint->search_start_time = (long)state->search_start_time;
				joint->distance_grace_ticks = state->distance_grace_ticks;
				joint->search_limit_ticks = state->search_limit_ticks;
				joint->prop_index = actor->prop_index;
				joint->has_requested_closing_line = false;
			}
			else
			{
				state->search_start_time = (real)joint->search_start_time;
				state->distance_grace_ticks = joint->distance_grace_ticks;
				state->search_limit_ticks = joint->search_limit_ticks;

				s_prop_state_view *node_state = prop_node_state(node);
#pragma inline_depth(0)
				s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)node);
#pragma inline_depth()
				long target_index = joint->prop_index;

				if (target_index != NONE)
				{
					s_prop_node_view *target = prop_node_get(target_index);
					s_prop_state_view *target_state = prop_node_state(target);

					if (target_state->observation_time > node_state->observation_time)
					{
						actor_update_object_knowledge(actor_index, node->object_index, NONE, actor->prop_index, target->actor_index, target_index);
						if (view)
						{
							s_prop_view_fields *target_view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)target);

							if (target_view)
								view->last_seen_position = target_view->last_seen_position;
						}
						goto done;
					}
					if (target_state->observation_time >= node_state->observation_time)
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
							if (view && view->last_seen_time != NONE)
							{
								s_prop_view_fields *other_view = prop_view_fields_get(other_prop);

								if (other_view)
									other_view->last_seen_position = view->last_seen_position;
							}
						}
					}
				}
				joint->prop_index = actor->prop_index;
			}
done:
			real seconds = (slot_random() + 1.0f) * 2.0f;
			state->callout_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * seconds);
			state->saved_prop_index = actor->prop_index;
		}
	}
	return element_index;
}

// Ends the search at its time limit, or once the grace time is over and the target has moved too far from
// where the actor believes it to be. Two to four seconds after the start the actor may say that it searches
// (0x2a).
// @retail 0x1b4bd0
short __stdcall actor_behavior_joint_search_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_1b *state = (s_slot_1b *)slot;
	short result = g_actor_behavior_result_continue;
	real elapsed = (real)g_game_time_globals->game_time - state->search_start_time;
	s_actor_view *actor = actor_get(actor_index);
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);
	long prop_index = actor->prop_index;

	bool far = true;

	if (prop_index != NONE && character && !(elapsed > (real)state->search_limit_ticks))
	{
		far = false;
		if (elapsed > (real)state->distance_grace_ticks)
		{
			s_prop_node_view *node = prop_node_get(prop_index);
			point3f position;

			object_get_world_position(node->object_index, &position);
			if (distance3d(&prop_node_state(node)->position, &position) > character->maximum_target_displacement)
				far = true;
		}
	}
	if (far)
		result = g_actor_behavior_result_none;

	if (result == g_actor_behavior_result_continue && state->callout_delay_ticks > 0 && prop_index != NONE)
	{
		if (--state->callout_delay_ticks == 0)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (clump_can_announce_search(node->prop_index, actor_index, actor->clump_object_index))
				ai_dialogue_request_actor_line(0x2a, actor_index, NULL, node->object_index, NONE);
		}
	}
	return result;
}

/* Inlining is off here to match the original's code. */
#pragma inline_depth(0)
// Picks the next search action in order and starts again from the first when the view of the target asks for
// it.
// @retail 0x1b4d10
short __stdcall actor_behavior_joint_search_choose(long actor_index, short level, long a, long b)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));

	actor->aiming_mode = 3;
	actor->aiming_direction_type = 2;
	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_by_index(actor->prop_index);

		if (view->needs_joint_search_restart)
		{
			view->needs_joint_search_restart = false;
			actor->slots[level].child_index = NONE;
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

	if (actor->clump_object_index != NONE)
	{
		long index = element_502420_get(actor->clump_object_index)->first_actor_index;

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

	if (state->saved_prop_index == index)
		state->saved_prop_index = NONE;
	if (state->element_index != NONE)
	{
		s_actor_joint_state *element = element_502424_get(state->element_index);

		if (element->target.prop_index == index)
			element->target.prop_index = NONE;
	}
}

// Requests a retreat while the actor's weapon is overheated.
// @retail 0x1b4f60
short __stdcall actor_behavior_retreat_overheat_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_get(actor_index)->weapon_status_flags & 1)
		result = 0x38;
	return result;
}

// Requests a retreat from whatever surprised the actor.
// @retail 0x1b4f90
short __stdcall actor_behavior_retreat_surprise_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->surprise_level > 0 && actor->surprise_prop_index != NONE)
	{
		s_slot_38 *state = (s_slot_38 *)slot;

		state->threat_prop_index = actor->surprise_prop_index;
		state->callout_type = NONE;
		state->has_retreat_request = true;
		result = 0x38;
	}
	return result;
}

// Requests a retreat from the target when the smoothed threat reaches the character's limit, unless the
// retreat group may not run now.
PRIVATE __forceinline word actor_retreat_check_pressure(s_slot *slot, long actor_index)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);
	s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

	if (actor->prop_index != NONE && character && actor->smoothed_threat >= character->threat_threshold)
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[0x38];

		if (handler->disabled_decision_stamp == g_actor_behavior_decision_stamp || (handler->mask & g_actor_behavior_state_mask) != g_actor_behavior_state_mask ||
			(((byte *)g_actor_behavior_allowed_types)[0x38 >> 3] & (1 << (0x38 & 7))) == 0)
		{
			return result;
		}

		s_slot_38 *state = (s_slot_38 *)slot;

		state->threat_prop_index = actor->prop_index;
		state->callout_type = 0x3d;
		state->has_retreat_request = true;
		return 0x38;
	}
	return result;
}

// Requests a retreat when the threat to the actor is too high.
// @retail 0x1b50e0
short __stdcall actor_behavior_retreat_pressure_trigger(long actor_index, s_slot *slot)
{
	return (short)actor_retreat_check_pressure(slot, actor_index);
}

// Requests a retreat when the shield is at the character's threshold or below.
// @retail 0x1b5180
short __stdcall actor_behavior_retreat_shield_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

	if (character && character->shield_threshold >= actor->shield_vitality)
	{
		s_slot_38 *state = (s_slot_38 *)slot;

		state->threat_prop_index = actor->prop_index;
		state->callout_type = 0x41;
		state->has_retreat_request = true;
		result = 0x38;
	}
	return result;
}

// Requests a retreat from a target in sight that is nearer than the character allows, unless the actor is to
// close in on it.
// @retail 0x1b51f0
short __stdcall actor_behavior_retreat_proximity_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

	if (character)
	{
		long prop_index = actor->prop_index;

		if (prop_index != NONE && !actor->is_close_approach_enabled)
		{
			s_prop_node_view *node = prop_node_get(prop_index);

			if (node->state >= 1 && node->state <= 2 && character->proximity_threshold > node->distance)
			{
				s_slot_38 *state = (s_slot_38 *)slot;

				state->threat_prop_index = prop_index;
				state->callout_type = 0x40;
				state->has_retreat_request = true;
				result = 0x38;
			}
		}
	}
	return result;
}

/* an actor type (g_actor_types_table in actor_props.cpp) and the type that leads it */
struct s_actor_type_definition
{
	char const *name;
	short unknown4;
	short leader_type;
};

extern s_actor_type_definition *g_actor_types_table[];

// Draws the next deterministic random number, from 0 to 1.
PRIVATE __forceinline real actor_retreat_random_fraction(void)
{
    s_random_globals *random_globals = g_random_seeds;
    dword *seed = &random_globals->deterministic_seed;
    *seed = 1664525 * *seed + 1013904223;
    return (real)(*seed >> 16) * (1.f / 65535.f);
}

// Rolls for a retreat after a leader died nearby (actor_on_ally_death queues this trigger), if no other
// member of the leader's type is left in the clump. A character without retreat settings always retreats.
// @retail 0x1b52a0
short __stdcall actor_behavior_retreat_leader_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_type_definition *type = g_actor_types_table[actor->behavior_class];
	short result = 0x38;
	long index = element_502420_get(actor->clump_object_index)->first_actor_index;

	s_actor_view *other;
	long other_index;
	while ((other = actor_search_next_clump_member(index, other_index)) != 0)
	{
		if (other->behavior_class == type->leader_type)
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
			accepted = character->leader_loss_chance > actor_retreat_random_fraction();
		if (accepted)
		{
			s_slot_38 *state = (s_slot_38 *)slot;

			state->threat_prop_index = actor->prop_index;
			state->callout_type = 0x3f;
			state->has_retreat_request = true;
		}
		else
			result = g_actor_behavior_result_none;
	}
done:
	return result;
}

// Rolls for a retreat after an ally of the actor's own type died nearby (actor_on_ally_death queues this
// trigger). Within two seconds of the last such loss another chance applies. A character without retreat
// settings always retreats.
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
			if (g_game_time_globals->game_time - actor->last_casualty_time < 2 * g_game_time_globals->ticks_per_second)
				chance = character->repeated_loss_chance;
			else
				chance = character->peer_loss_chance;
		}
		if (!(chance > slot_random()))
			result = g_actor_behavior_result_none;
	}
	actor->last_casualty_time = g_game_time_globals->game_time;
	return result;
}

// Requests a rally (type 0x46) when the actor needs to get away but its retreat has just failed. The retreat
// group is then blocked until the actor starts to search for its target (actor_behavior_search_start).
// @retail 0x1b5470
short __stdcall actor_behavior_retreat_rally_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_behavior_retreat_priority(actor_index) >= 3 && g_actor_behavior_handler_table[0x3a]->disabled_decision_stamp == g_actor_behavior_decision_stamp)
	{
		actor_get(actor_index)->is_retreat_blocked = true;
		result = 0x46;
	}
	return result;
}

/* the children of the joint search, in the order in which they are tried */
s_slot_child g_actor_behavior_joint_search_child_table[6] =
{
	{0x20, 0, -2, {0}, -1.0f, 0, 0},
	{0x1f, 0, 7, {0}, 1.0f, 0, 0},
	{0x1d, 0, NONE, {0}, 0.0f, 0, 0},
	{0x1c, 0, NONE, {0}, 0.0f, 0, 0},
	{0x1e, 0, NONE, {0}, 0.0f, 0, 0},
	{5, 0, NONE, {0}, 0.0f, 0, 0},
};

/* The actor states in which a behavior may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for an
   actor on foot, driving or riding along. Each of these masks is copied into its handler at start-up. */
long g_actor_behavior_joint_search_mask = 0x7fc;

/* a joint of one to ten actors, whose invitations expire after 50 seconds */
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
static c_slot_mask_initializer actor_joint_search_initialize_mask(g_actor_behavior_joint_search.base.head.mask, g_actor_behavior_joint_search_mask);

long g_actor_behavior_retreat_overheat_trigger_mask = 0x780;

s_slot_handler_0 g_actor_behavior_retreat_overheat =
{
	0x44, 0, 0, -2, 0, actor_behavior_retreat_overheat_trigger
};
static c_slot_mask_initializer actor_retreat_overheat_initialize_mask(g_actor_behavior_retreat_overheat.mask, g_actor_behavior_retreat_overheat_trigger_mask);

s_slot_handler_0 g_actor_behavior_retreat_surprise =
{
	0x43, 0, 0x7ff, -2, 0, actor_behavior_retreat_surprise_trigger
};

long g_actor_behavior_retreat_outmatched_trigger_mask = 0xff0;

s_slot_handler_0 g_actor_behavior_retreat_outmatched =
{
	0x3d, 0, 0, -2, 0, actor_behavior_retreat_outmatched_trigger
};
static c_slot_mask_initializer actor_retreat_outmatched_initialize_mask(g_actor_behavior_retreat_outmatched.mask, g_actor_behavior_retreat_outmatched_trigger_mask);

long g_actor_behavior_retreat_pressure_trigger_mask = 0xff0;

s_slot_handler_0 g_actor_behavior_retreat_pressure =
{
	0x40, 0, 0, -2, 0, actor_behavior_retreat_pressure_trigger
};
static c_slot_mask_initializer actor_retreat_pressure_initialize_mask(g_actor_behavior_retreat_pressure.mask, g_actor_behavior_retreat_pressure_trigger_mask);

long g_actor_behavior_retreat_shield_trigger_mask = 0xff0;

s_slot_handler_0 g_actor_behavior_retreat_shield =
{
	0x3c, 0, 0, -2, 0, actor_behavior_retreat_shield_trigger
};
static c_slot_mask_initializer actor_retreat_shield_initialize_mask(g_actor_behavior_retreat_shield.mask, g_actor_behavior_retreat_shield_trigger_mask);

long g_actor_behavior_retreat_proximity_trigger_mask = 0xff0;

s_slot_handler_0 g_actor_behavior_retreat_proximity =
{
	0x41, 0, 0, -2, 0, actor_behavior_retreat_proximity_trigger
};
static c_slot_mask_initializer actor_retreat_proximity_initialize_mask(g_actor_behavior_retreat_proximity.mask, g_actor_behavior_retreat_proximity_trigger_mask);

s_slot_handler_0 g_actor_behavior_retreat_leader =
{
	0x3e, 0, 0x7ff, -2, 0, actor_behavior_retreat_leader_trigger
};

s_slot_handler_0 g_actor_behavior_retreat_casualty =
{
	0x3f, 0, 0x7ff, -2, 0, actor_behavior_retreat_casualty_trigger
};

long g_actor_behavior_retreat_rally_trigger_mask = 0xff0;

s_slot_handler_0 g_actor_behavior_retreat_rally =
{
	0x4a, 0, 0, -2, 0, actor_behavior_retreat_rally_trigger
};
static c_slot_mask_initializer actor_retreat_rally_initialize_mask(g_actor_behavior_retreat_rally.mask, g_actor_behavior_retreat_rally_trigger_mask);

s_slot_handler_0 g_actor_behavior_retreat_grenade =
{
	0x39, 0, NONE, -2, 0, actor_behavior_retreat_grenade_trigger
};

// Marks the search for the target as finished when the actor leaves the joint. One participant may say
// so (0x34), unless the target is in plain sight. The joint forgets its target if this actor supplied it.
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
			view->is_joint_search_finished = true;
			if (node->visibility < 2 && !group->has_requested_closing_line &&
				clump_can_announce_search(node->prop_index, actor_index, actor->clump_object_index))
			{
				ai_dialogue_request_actor_line(0x34, actor_index, NULL, node->object_index, NONE);
				group->has_requested_closing_line = true;
			}
		}
	}

	if (group->prop_index != NONE && prop_node_get(group->prop_index)->actor_index == actor_index)
		group->prop_index = NONE;
}

// Requests a retreat when the target is stronger than the actor by the character's threshold and pays
// attention to it (0.8 or more), unless the retreat group may not run now.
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

			if (character && character->strength_gap_threshold > 0.0f && view->strength_advantage >= character->strength_gap_threshold && view->enemy_attention >= 0.8f)
			{
				s_slot_handler *handler = g_actor_behavior_handler_table[0x38];

				if (handler->disabled_decision_stamp != g_actor_behavior_decision_stamp && (handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
					(((byte *)g_actor_behavior_allowed_types)[0x38 >> 3] & (1 << (0x38 & 7))) != 0)
				{
					s_slot_38 *state = (s_slot_38 *)slot;

					state->threat_prop_index = actor->prop_index;
					state->callout_type = 0x3e;
					state->has_retreat_request = true;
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

// May throw a grenade between the actor and its threat, by the character's chance and once the last throw is
// long enough ago. The threat must be beyond the grenade's minimum distance. The grenade goes halfway to it,
// but never nearer than that distance. The trigger itself never starts a behavior.
// @retail 0x1b54d0
short __stdcall actor_behavior_retreat_grenade_trigger(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    if (actor->threat_prop_index != NONE)
    {
        byte *entry = (byte *)actor_get_current_grenade_settings(actor_index);
        s_prop_node_view *node = prop_node_get(actor->threat_prop_index);
        if (g_ai_shared_state->grenades_enabled && entry && *(short *)(entry + 6) != NONE &&
            *(signed char *)((byte *)node + 0x27) >= 1 && node->distance > *(real *)(entry + 0x18) &&
            *(short *)((byte *)actor + 0x7c4) <= 0 &&
            (*(long *)((byte *)actor + 0x7c8) == NONE ||
             (g_game_time_globals->game_time - *(long *)((byte *)actor + 0x7c8)) * g_game_time_globals->rate >= *(real *)(entry + 0x28)))
        {
            byte *character = (byte *)actor_get_character_retreat_settings(actor_index);
            if (random_draw_fraction(&g_random_seeds->deterministic_seed) < *(real *)(character + 0x40) && actor->clump_object_index != NONE)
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
