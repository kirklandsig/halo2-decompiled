// @flags /O2 /arch:SSE /Gr
// Actors searching for the same target share the latest sighting and a time limit.
// Retreat triggers can pass a threat and a line of dialogue to the retreat group.

#include "base_definitions.h"
#include "actor_datum.h"
#include "object_script_values.h"
#include "actor_behavior.h"
#include "actor_behavior_retreat.h"
#include "actor_threat_assessment.h"
#include "props.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "actor_behavior_search_and_retreat.h"
#include "simulation_entity_create.h"
#include "ai_clumps.h"
#include "actor_behavior_retreat_start.h"
#include "character_tag_accessors.h"
#include "aim_assist_and_behavior_choice.h"
#include "actor_props.h"
#include "actor_object_knowledge.h"
#include "render_light_setup.h"
#include "random_fraction.h"
#include "actor_behavior_flee_projectile.h"
#include "layout_checks.h"

enum
{
	k_joint_search_priority = 3,
	k_joint_search_minimum = 1,
	k_joint_search_states = 0x7fc,
	k_joint_search_handler = 1,
	k_overheat_retreat_states = 0x780,
	k_retreat_trigger_states = 0xff0,
	k_weapon_overheated_flag = 1,
	k_repeated_loss_seconds = 2,
	_grenade_probe_timer = 7,
	_dialogue_search_start = 0x2a,
	_dialogue_search_end = 0x34,
	_dialogue_retreat_outmatched = 0x3e,
	_dialogue_retreat_leader_loss = 0x3f,
	_dialogue_retreat_proximity = 0x40,
	_dialogue_retreat_shield = 0x41
};

#define k_search_callout_seconds 2.0f
#define k_search_invitation_seconds 50.0f
#define k_grenade_probe_delay_seconds 1.0f
#define k_outmatched_attention 0.8f

struct s_joint_search_slot
{
	s_slot_header header;
	bool is_initiator;
	byte unknown0d[3];
	long joint_index;
	byte unknown14[0x1c - 0x14];
	real search_start_time;
	short callout_delay_ticks;
	byte unknown22[0x24 - 0x22];
	long saved_prop_ref_index;
	short distance_grace_ticks;
	short search_limit_ticks;
	byte unknown2c[0x40 - 0x2c];
};

CHECK_SIZE(s_joint_search_slot, sizeof(s_slot));
CHECK_OFFSET(s_joint_search_slot, search_start_time, 0x1c);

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

// The group keeps the prop reference of the member with the newest sighting.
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
	byte unknown8d[0xbc - 0x8d];
};
CHECK_SIZE(s_joint_search, sizeof(joint_state));
CHECK_OFFSET(s_joint_search, prop_ref_index, 0x88);
CHECK_OFFSET(s_joint_search, has_requested_closing_line, 0x8c);

void __stdcall actor_behavior_joint_search_leave(long actor_index, s_slot *slot, s_joint_search *group);
short __stdcall actor_behavior_retreat_outmatched_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_retreat_grenade_trigger(long actor_index, s_slot *slot);

// The character sets thresholds for direct threats and chances for losses in the clump.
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
	byte unknown38[0x40 - 0x38];
	real grenade_throw_chance;
};
CHECK_OFFSET(s_character_retreat_settings, grenade_throw_chance, 0x40);

/* Inlining is off here to match the original's code. */
#pragma inline_depth(0)
// An actor can start searching for a recently seen target or join a search for the same object.
// Pursuit and close approach take precedence.
// @retail 0x1b4680
short __stdcall actor_behavior_joint_search_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));

	if (actor->is_pursuing_aggressively || actor->is_close_approach_enabled)
		result = 0;
	else if (actor->prop_ref_index != NONE)
	{
		s_prop_node_view *node = (s_prop_node_view *)(g_prop_references->data + (actor->prop_ref_index & 0xffff) * sizeof(s_prop_node_view));
		s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)node);
		bool found = false;

		if (view && !view->is_joint_search_finished && actor_get_character_search_settings(actor_index))
		{
			if (view->threat_level == _threat_recently_seen)
				found = true;
			else
			{
				s_slot_entry_iterator iterator;
				s_slot_memory_entry *entry;

				iterator.actor_index = actor_index;
				iterator.reference.block_or_type = _behavior_joint_search;
				iterator.reference.entry_index = NONE;
				for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
				{
					s_actor_joint_state *joint = (s_actor_joint_state *)(g_joint_states->data + (entry->joint_index & 0xffff) * sizeof(s_actor_joint_state));

					if (joint->target.prop_ref_index != NONE &&
						((s_prop_node_view *)(g_prop_references->data + (joint->target.prop_ref_index & 0xffff) * sizeof(s_prop_node_view)))->object_index == node->object_index)
					{
						found = true;
						break;
					}
				}
			}
		}
		if (found)
			result = k_joint_search_priority;
	}
	return result;
}
#pragma inline_depth()

// Joins or creates a search for the same target and returns its joint index or NONE. The initiator draws
// the shared grace period and time limit. A newcomer takes the group's newer sighting or shares its own
// if newer. Some calls stay out of line to match the original's code.
// @retail 0x1b47b0
long __stdcall actor_behavior_joint_search_join(long actor_index, s_slot *slot)
{
	long joint_index = NONE;
	s_joint_search_slot *state = (s_joint_search_slot *)slot;
	s_actor_view *actor = actor_get(actor_index);
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);

	if (actor->prop_ref_index != NONE && character)
	{
		// Invitations identify the same target by object, since each actor has its own prop reference.
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_slot_entry_iterator iterator;
		s_slot_memory_entry *entry;

		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = _behavior_joint_search;
		iterator.reference.entry_index = NONE;
		for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
		{
			s_actor_joint_state *group = joint_state_get(entry->joint_index);

			if (group->target.prop_ref_index != NONE && prop_node_get(group->target.prop_ref_index)->object_index == node->object_index &&
				joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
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
				state->is_initiator = true;
				state->joint_index = created;
			}
			joint_index = created;
		}
		if (joint_index != NONE)
		{
			s_joint_search *joint = (s_joint_search *)joint_state_get(joint_index);

			// The initiator draws both durations once for the whole group.
			if (state->is_initiator)
			{
#pragma inline_depth(0)
				real grace_seconds = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, character->minimum_grace_time, character->maximum_grace_time);
				real search_seconds = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, character->minimum_search_time, character->maximum_search_time);
#pragma inline_depth()

				state->search_start_time = (real)g_game_time_globals->game_time;
				state->distance_grace_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * grace_seconds);
				state->search_limit_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * search_seconds);
				joint->search_start_time = (long)state->search_start_time;
				joint->distance_grace_ticks = state->distance_grace_ticks;
				joint->search_limit_ticks = state->search_limit_ticks;
				joint->prop_ref_index = actor->prop_ref_index;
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
				long target_index = joint->prop_ref_index;

				// Take a newer sighting from the group. An equal timestamp needs no exchange.
				if (target_index != NONE)
				{
					s_prop_node_view *target = prop_node_get(target_index);
					s_prop_state_view *target_state = prop_node_state(target);

					if (target_state->observation_time > node_state->observation_time)
					{
						actor_update_object_knowledge(actor_index, node->object_index, NONE, actor->prop_ref_index, target->actor_index, target_index);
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

				// Share the newer observation with everyone who accepted.
				for (short i = 0; i < k_maximum_joint_participants; i++)
				{
					long other_index = joint->participants[i].actor_index;

					if (other_index != NONE && joint->participants[i].status == _participant_accepted)
					{
						long other_prop = actor_resolve_object_prop(node->object_index, other_index, false);

						if (other_prop != NONE)
						{
							actor_update_object_knowledge(other_index, node->object_index, NONE, other_prop, actor_index, actor->prop_ref_index);
							if (view && view->last_seen_time != NONE)
							{
								s_prop_view_fields *other_view = prop_view_fields_get(other_prop);

								if (other_view)
									other_view->last_seen_position = view->last_seen_position;
							}
						}
					}
				}
				joint->prop_ref_index = actor->prop_ref_index;
			}
done:
			// Stagger the callouts even when actors join on the same tick.
			real seconds = (slot_random() + 1.0f) * k_search_callout_seconds;
			state->callout_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * seconds);
			state->saved_prop_ref_index = actor->prop_ref_index;
		}
	}
	return joint_index;
}

// Ends the search if the target or settings are missing, the time limit has passed, or after the grace
// period the target is too far from its recorded position. Each actor may announce the search
// two to four seconds after joining.
// @retail 0x1b4bd0
short __stdcall actor_behavior_joint_search_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_joint_search_slot *state = (s_joint_search_slot *)slot;
	short result = g_actor_behavior_result_continue;
	real elapsed = (real)g_game_time_globals->game_time - state->search_start_time;
	s_actor_view *actor = actor_get(actor_index);
	s_character_search_settings *character = (s_character_search_settings *)actor_get_character_search_settings(actor_index);
	long prop_ref_index = actor->prop_ref_index;

	bool end_search = true;

	if (prop_ref_index != NONE && character && !(elapsed > (real)state->search_limit_ticks))
	{
		end_search = false;
		if (elapsed > (real)state->distance_grace_ticks)
		{
			s_prop_node_view *node = prop_node_get(prop_ref_index);
			point3f position;

			object_get_world_position(node->object_index, &position);
			if (distance3d(&prop_node_state(node)->position, &position) > character->maximum_target_displacement)
				end_search = true;
		}
	}
	if (end_search)
		result = g_actor_behavior_result_none;

	if (result == g_actor_behavior_result_continue && state->callout_delay_ticks > 0 && prop_ref_index != NONE)
	{
		if (--state->callout_delay_ticks == 0)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_ref_index);

			if (clump_can_announce_search(node->prop_index, actor_index, actor->clump_index))
				ai_dialogue_request_actor_line(_dialogue_search_start, actor_index, NULL, node->object_index, NONE);
		}
	}
	return result;
}

/* Inlining is off here to match the original's code. */
#pragma inline_depth(0)
// Picks the next search action in order and starts again from the first when the view of the target asks for
// it.
// @retail 0x1b4d10
short __stdcall actor_behavior_joint_search_choose(long actor_index, short level, long candidate_slot, long joint_address)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));

	actor->aiming_mode = _actor_aim_while_moving;
	actor->aiming_direction_type = _actor_direction_target;
	if (actor->prop_ref_index != NONE)
	{
		s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_by_index(actor->prop_ref_index);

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

static inline s_actor_view *actor_search_next_clump_member(long &next, long &current)
{
	s_actor_view *member = NULL;
	if (next != NONE)
	{
		member = actor_get(next);
		current = next;
		next = member->next_index;
	}
	return member;
}

// Returns the number of other clump members added as candidates for a search invitation.
// @retail 0x1b4e70
short __stdcall actor_behavior_joint_search_invite(long actor_index, long joint_index, long behavior_address, long request_address)
{
	s_actor_view *actor = actor_get(actor_index);
	long count = 0;

	if (actor->clump_index != NONE)
	{
		long index = clump_get_by_index(actor->clump_index)->first_actor_index;

		s_actor_view *other;
		long other_index;
		while ((other = actor_search_next_clump_member(index, other_index)) != NULL)
		{
			if (actor != other && joint_add_candidate(joint_index, other_index, k_joint_search_priority, 1.0f))
				count++;
		}
	}
	return (short)count;
}

// Clears a matching target reference from the actor's search slot and the joint.
// @retail 0x1b4f10
void __stdcall actor_behavior_joint_search_release(long actor_index, s_slot *slot, long index)
{
	s_joint_search_slot *state = (s_joint_search_slot *)slot;

	if (state->saved_prop_ref_index == index)
		state->saved_prop_ref_index = NONE;
	if (state->joint_index != NONE)
	{
		s_actor_joint_state *group = joint_state_get(state->joint_index);

		if (group->target.prop_ref_index == index)
			group->target.prop_ref_index = NONE;
	}
}

// Requests a retreat while the actor's weapon is overheated.
// @retail 0x1b4f60
short __stdcall actor_behavior_retreat_overheat_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_get(actor_index)->weapon_status_flags & k_weapon_overheated_flag)
		result = _behavior_retreat_group;
	return result;
}

// Requests a retreat from whatever surprised the actor.
// @retail 0x1b4f90
short __stdcall actor_behavior_retreat_surprise_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->surprise_level > 0 && actor->surprise_prop_ref_index != NONE)
	{
		s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

		state->threat_prop_ref_index = actor->surprise_prop_ref_index;
		state->callout_type = NONE;
		state->has_retreat_request = true;
		result = _behavior_retreat_group;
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

	if (actor->prop_ref_index != NONE && character && actor->smoothed_threat >= character->threat_threshold)
	{
		s_slot_handler *handler = g_actor_behavior_handler_table[_behavior_retreat_group];

		if (handler->disabled_decision_stamp == g_actor_behavior_decision_stamp || (handler->mask & g_actor_behavior_state_mask) != g_actor_behavior_state_mask ||
			(((byte *)g_actor_behavior_allowed_types)[(long)_behavior_retreat_group >> 3] & (1 << ((long)_behavior_retreat_group & 7))) == 0)
		{
			return result;
		}

		s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

		state->threat_prop_ref_index = actor->prop_ref_index;
		state->callout_type = _dialogue_retreat_default;
		state->has_retreat_request = true;
		return _behavior_retreat_group;
	}
	return result;
}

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
		s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

		state->threat_prop_ref_index = actor->prop_ref_index;
		state->callout_type = _dialogue_retreat_shield;
		state->has_retreat_request = true;
		result = _behavior_retreat_group;
	}
	return result;
}

// Requests a retreat if the target is perceived or just lost and closer than the character allows.
// The actor skips this check when close approach is enabled.
// @retail 0x1b51f0
short __stdcall actor_behavior_retreat_proximity_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;
	s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

	if (character)
	{
		long prop_ref_index = actor->prop_ref_index;

		if (prop_ref_index != NONE && !actor->is_close_approach_enabled)
		{
			s_prop_node_view *node = prop_node_get(prop_ref_index);

			if (node->state >= _prop_perceived && node->state <= _prop_just_lost && character->proximity_threshold > node->distance)
			{
				s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

				state->threat_prop_ref_index = prop_ref_index;
				state->callout_type = _dialogue_retreat_proximity;
				state->has_retreat_request = true;
				result = _behavior_retreat_group;
			}
		}
	}
	return result;
}

// Keep the forced inline draw here. Other retreat checks use the ordinary inline slot_random.
PRIVATE __forceinline real actor_retreat_random_fraction(void)
{
	s_random_globals *random_globals = g_random_seeds;
	dword *seed = &random_globals->deterministic_seed;
	*seed = 1664525 * *seed + 1013904223;
	return (real)(*seed >> 16) * (1.f / 65535.f);
}

// After a nearby leader dies, actor_on_ally_death queues this check. If no leader of that type remains
// in the clump, the actor rolls for retreat. Without retreat settings it skips the roll and requests retreat.
// @retail 0x1b52a0
short __stdcall actor_behavior_retreat_leader_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_kind_definition *type = g_actor_types_table[actor->behavior_class];
	short result = _behavior_retreat_group;
	long index = clump_get_by_index(actor->clump_index)->first_actor_index;

	s_actor_view *other;
	long other_index;
	while ((other = actor_search_next_clump_member(index, other_index)) != NULL)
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
			s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

			state->threat_prop_ref_index = actor->prop_ref_index;
			state->callout_type = _dialogue_retreat_leader_loss;
			state->has_retreat_request = true;
		}
		else
			result = g_actor_behavior_result_none;
	}
done:
	return result;
}

// For a nearby death of the same actor type, actor_on_ally_death queues a retreat roll. A second check
// within two seconds uses the repeated loss chance. Without settings the chance is 1, so only a draw of
// exactly 1 fails.
// @retail 0x1b53a0
short __stdcall actor_behavior_retreat_casualty_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = _behavior_retreat_group;

	if (result != g_actor_behavior_result_none)
	{
		real chance = 1.0f;
		s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

		if (character)
		{
			if (g_game_time_globals->game_time - actor->last_casualty_time < k_repeated_loss_seconds * g_game_time_globals->ticks_per_second)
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

// Requests a rally when the actor needs to get away but its retreat has just failed. The retreat
// group is then blocked until the actor starts to search for its target (actor_behavior_search_start).
// @retail 0x1b5470
short __stdcall actor_behavior_retreat_rally_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;

	if (actor_behavior_retreat_priority(actor_index) >= k_retreat_priority &&
		g_actor_behavior_handler_table[_behavior_retreat]->disabled_decision_stamp == g_actor_behavior_decision_stamp)
	{
		actor_get(actor_index)->is_retreat_blocked = true;
		result = _behavior_rally;
	}
	return result;
}

/* the children of the joint search, in the order in which they are tried */
s_slot_child g_actor_behavior_joint_search_child_table[] =
{
	{_behavior_blocker_leap, 0, _group_start_timer, {0}, -1.0f, 0, 0},
	{_behavior_grenade_probe, 0, _grenade_probe_timer, {0}, k_grenade_probe_delay_seconds, 0, 0},
	{_behavior_shoot_blocker, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_inspect_trigger, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_suppressive_fire, 0, NONE, {0}, 0.0f, 0, 0},
	{_behavior_hold_position, 0, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_joint_search_mask = k_joint_search_states;

s_slot_handler_1x g_actor_behavior_joint_search =
{
	{
		{
			_behavior_joint_search, _slot_group, 0, k_initial_decision_stamp, 0,
			actor_behavior_joint_search_priority, actor_behavior_joint_search_evaluate, joint_initiate_b, joint_leave, NONE, {0},
			0, actor_behavior_joint_search_release, 0, 0, 0, 0, k_joint_search_handler
		},
		joint_choose_behavior, (long)NUMBEROF(g_actor_behavior_joint_search_child_table), g_actor_behavior_joint_search_child_table
	},
	(t_slot_proc)actor_behavior_joint_search_join, (t_slot_release)actor_behavior_joint_search_leave, (t_slot_proc4)actor_behavior_joint_search_choose, (t_slot_proc4)actor_behavior_joint_search_invite,
	k_joint_search_minimum, k_maximum_joint_participants, k_search_invitation_seconds
};
static c_slot_mask_initializer actor_joint_search_initialize_mask(g_actor_behavior_joint_search.base.head.mask, g_actor_behavior_joint_search_mask);

long g_actor_behavior_retreat_overheat_trigger_mask = k_overheat_retreat_states;

s_slot_handler_0 g_actor_behavior_retreat_overheat =
{
	_behavior_retreat_overheat, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_overheat_trigger
};
static c_slot_mask_initializer actor_retreat_overheat_initialize_mask(g_actor_behavior_retreat_overheat.mask, g_actor_behavior_retreat_overheat_trigger_mask);

s_slot_handler_0 g_actor_behavior_retreat_surprise =
{
	_behavior_retreat_surprise, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0, actor_behavior_retreat_surprise_trigger
};

long g_actor_behavior_retreat_outmatched_trigger_mask = k_retreat_trigger_states;

s_slot_handler_0 g_actor_behavior_retreat_outmatched =
{
	_behavior_retreat_outmatched, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_outmatched_trigger
};
static c_slot_mask_initializer actor_retreat_outmatched_initialize_mask(g_actor_behavior_retreat_outmatched.mask, g_actor_behavior_retreat_outmatched_trigger_mask);

long g_actor_behavior_retreat_pressure_trigger_mask = k_retreat_trigger_states;

s_slot_handler_0 g_actor_behavior_retreat_pressure =
{
	_behavior_retreat_pressure, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_pressure_trigger
};
static c_slot_mask_initializer actor_retreat_pressure_initialize_mask(g_actor_behavior_retreat_pressure.mask, g_actor_behavior_retreat_pressure_trigger_mask);

long g_actor_behavior_retreat_shield_trigger_mask = k_retreat_trigger_states;

s_slot_handler_0 g_actor_behavior_retreat_shield =
{
	_behavior_retreat_shield, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_shield_trigger
};
static c_slot_mask_initializer actor_retreat_shield_initialize_mask(g_actor_behavior_retreat_shield.mask, g_actor_behavior_retreat_shield_trigger_mask);

long g_actor_behavior_retreat_proximity_trigger_mask = k_retreat_trigger_states;

s_slot_handler_0 g_actor_behavior_retreat_proximity =
{
	_behavior_retreat_proximity, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_proximity_trigger
};
static c_slot_mask_initializer actor_retreat_proximity_initialize_mask(g_actor_behavior_retreat_proximity.mask, g_actor_behavior_retreat_proximity_trigger_mask);

s_slot_handler_0 g_actor_behavior_retreat_leader =
{
	_behavior_retreat_leader, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0, actor_behavior_retreat_leader_trigger
};

s_slot_handler_0 g_actor_behavior_retreat_casualty =
{
	_behavior_retreat_casualty, _slot_trigger, k_any_alert_on_foot_mask, k_initial_decision_stamp, 0, actor_behavior_retreat_casualty_trigger
};

long g_actor_behavior_retreat_rally_trigger_mask = k_retreat_trigger_states;

s_slot_handler_0 g_actor_behavior_retreat_rally =
{
	_behavior_retreat_rally, _slot_trigger, 0, k_initial_decision_stamp, 0, actor_behavior_retreat_rally_trigger
};
static c_slot_mask_initializer actor_retreat_rally_initialize_mask(g_actor_behavior_retreat_rally.mask, g_actor_behavior_retreat_rally_trigger_mask);

s_slot_handler_0 g_actor_behavior_retreat_grenade =
{
	_behavior_retreat_grenade, _slot_trigger, NONE, k_initial_decision_stamp, 0, actor_behavior_retreat_grenade_trigger
};

// One member may announce the end of the search while visual detection is below clear.
// If this actor supplied the latest sighting, leaving also clears the group's target.
// @retail 0x1b4d90
void __stdcall actor_behavior_joint_search_leave(long actor_index, s_slot *slot, s_joint_search *group)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_ref_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_ref_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view)
		{
			view->is_joint_search_finished = true;
			if (node->visibility < _detection_clear && !group->has_requested_closing_line &&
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

// Requests retreat if the group can run, the target's strength advantage meets a positive threshold
// and its attention to the actor is at least 0.8.
// @retail 0x1b4fe0
short __stdcall actor_behavior_retreat_outmatched_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_ref_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_ref_index));

		if (view)
		{
			s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);

			if (character && character->strength_gap_threshold > 0.0f && view->strength_advantage >= character->strength_gap_threshold && view->enemy_attention >= k_outmatched_attention)
			{
				s_slot_handler *handler = g_actor_behavior_handler_table[_behavior_retreat_group];

				if (handler->disabled_decision_stamp != g_actor_behavior_decision_stamp && (handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
					(((byte *)g_actor_behavior_allowed_types)[(long)_behavior_retreat_group >> 3] & (1 << ((long)_behavior_retreat_group & 7))) != 0)
				{
					s_retreat_group_slot *state = (s_retreat_group_slot *)slot;

					state->threat_prop_ref_index = actor->prop_ref_index;
					state->callout_type = _dialogue_retreat_outmatched;
					state->has_retreat_request = true;
					result = _behavior_retreat_group;
				}
			}
		}
	}

	return result;
}

// May plan a grenade throw if the threat is beyond minimum range and the cooldown has elapsed. The
// character sets the chance. The aim point is halfway to the recorded threat position or at minimum range,
// whichever is farther. The trigger itself never starts a behavior.
// @retail 0x1b54d0
short __stdcall actor_behavior_retreat_grenade_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->threat_prop_ref_index != NONE)
	{
		s_character_grenade_settings *entry = (s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
		s_prop_node_view *node = prop_node_get(actor->threat_prop_ref_index);
		// Check visual detection as a signed byte before spending a random draw.
		if (g_ai_shared_state->grenades_enabled && entry && entry->throw_setting != NONE &&
			*(signed char *)&node->visibility >= _detection_faint && node->distance > entry->minimum_distance &&
			actor->grenade_attempt_ticks <= 0 &&
			(actor->last_throw_time == NONE ||
			 (g_game_time_globals->game_time - actor->last_throw_time) * g_game_time_globals->seconds_per_tick >= entry->throw_cooldown_time))
		{
			s_character_retreat_settings *character = (s_character_retreat_settings *)actor_get_character_retreat_settings(actor_index);
			if (random_draw_fraction(&g_random_seeds->deterministic_seed) < character->grenade_throw_chance && actor->clump_index != NONE)
			{
				s_prop_state_view *state = (s_prop_state_view *)prop_state_get_from_ref((s_prop_datum *)node);
				vector3f direction;
				vector3d_from_points3d(&actor->position, &state->position, &direction);
				real distance = vector3f_normalize_get_length(&direction);
				if (distance > 0.0f)
				{
					if (distance > entry->minimum_distance * 2.0f)
						distance *= 0.5f;
					else
						distance = entry->minimum_distance;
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
