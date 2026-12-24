// @flags /O2 /arch:SSE /Gr
/* The scenario's ai triggers and scenes. A trigger is a named set of conditions on a squad or squad group;
   squads change their orders and scripts make decisions by them. A scene is a command script for several
   actors: the code here finds the best actors for its roles and starts it. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "ai_script_commands.h"
#include "bit_vector.h"
#include <string.h>

/* Each condition occupies 0x38 bytes. See s_ai_trigger_condition_parameters for the fields. */
struct s_ai_trigger_condition
{
	byte unknown00[0x38];
};

struct s_ai_trigger
{
	char name[0x20];
	byte flags;
	byte unknown21[3];
	short combine_mode;
	byte unknown26[2];
	long condition_count;
	s_ai_trigger_condition *conditions;
};

struct s_scenario_ai_triggers_view
{
	byte unknown000[0x248];
	long trigger_count;
	s_ai_trigger *triggers;
};

/* Only triggers with flag 1 set their bit when they first hold. */
extern void *g_ai_trigger_latched_flags;

extern long g_ai_script_context_squad;
long __stdcall hs_start_expression_thread(long expression_index, bool option);

struct s_ai_order_script_reference
{
	byte field_0[0x4c];
	short script_index;
	byte field_4e[0x7c - 0x4e];
};

struct s_ai_trigger_script_entry
{
	byte field_0[0x24];
	long root_expression_index;
};

struct s_scenario_ai_order_scripts
{
	byte field_0[0x1bc];
	s_ai_trigger_script_entry *scripts;
	byte field_1c0[0x244 - 0x1c0];
	s_ai_order_script_reference *orders;
};

// Starts the script of an order, if it has one, for the squad or squad group of the ai index.
// @retail 0x291740
void ai_order_start_script(short order_index, long ai_index)
{
	s_scenario_ai_order_scripts *scenario = (s_scenario_ai_order_scripts *)g_scenario;
	s_ai_order_script_reference *order = &scenario->orders[order_index];
	switch (order->script_index)
	{
	case NONE:
		break;
	default:
		g_ai_script_context_squad = ai_index;
		hs_start_expression_thread(scenario->scripts[order->script_index].root_expression_index, false);
		break;
	}
}

bool __stdcall ai_group_condition_is_met(s_ai_trigger_condition *condition, long squad_group_index, bool *result);
bool ai_squad_condition_is_met(s_ai_trigger_condition *condition, long squad_index, bool *result);

struct s_ai_scene_role
{
	byte field_0[8];
	long variant_count;
	long *variant_names;
};

struct s_ai_scene_partial_cast
{
	long actor_indices[20];
	long variant_names[20];
};

struct s_ai_scene_character_variant
{
	long field_0;
	short model_variant_index;
	short field_6;
	long casting_name;
};

struct s_ai_scene_character_options
{
	byte field_0[0x2c];
	long variant_count;
	s_ai_scene_character_variant *variants;
};

real vocalization_get_player_weight(long object_index);

// An actor already cast, without a unit or without a suitable variant scores zero. Otherwise the score
// is the speaker weight plus 1 for keeping the current variant. A role with no variant list always
// earns that bonus and leaves variant_name at zero. Only a change sets variant_index to a model index.
// @retail 0x291800
real ai_scene_score_candidate(long actor_index, s_ai_scene_role const *role, s_ai_scene_partial_cast const *partial_cast,
	short cast_count, long *variant_name, short *variant_index)
{
	real score = 0.0f;
	s_actor_view *actor;
	bool has_current_variant;
	*variant_name = 0;
	*variant_index = NONE;
	for (short i = 0; i < cast_count; i++)
	{
		if (partial_cast->actor_indices[i] == actor_index)
			goto done;
	}
	actor = actor_get(actor_index);
	if (actor->unit_index == NONE)
		goto done;
	long role_variant_count = role->variant_count;
	if (role_variant_count > 0)
	{
		byte *unit = (byte *)object_get(actor->unit_index);
		long *unit_variant = (long *)(unit + *(short *)(unit + 0x342));
		if (unit_variant[0] == NONE)
			goto done;
		for (short j = 0; j < cast_count; j++)
		{
			if (partial_cast->variant_names[j] == unit_variant[1])
				goto choose_alternative;
		}
		for (short role_variant_index = 0; role_variant_index < role_variant_count; role_variant_index++)
		{
			if (role->variant_names[role_variant_index] == unit_variant[1])
			{
				*variant_name = unit_variant[1];
				goto keep_current;
			}
		}
choose_alternative:
		// Take the first unused name in role order that this character can supply.
		{
			s_ai_scene_character_options *character = (s_ai_scene_character_options *)g_tag_instances[(*(long *)((byte *)actor + 0x54)) & 0xffff].bytes;
			long character_variant_count = character->variant_count;
			if (character_variant_count <= 0)
				goto done;
			for (short option_index = 0; option_index < role_variant_count; option_index++)
			{
				long const *wanted_name = &role->variant_names[option_index];
				for (short k = 0; k < cast_count; k++)
				{
					if (partial_cast->variant_names[k] == *wanted_name)
						goto next_option;
				}
				for (short character_variant_index = 0; character_variant_index < character_variant_count; character_variant_index++)
				{
					s_ai_scene_character_variant const *character_variant = &character->variants[character_variant_index];
					if (character_variant->casting_name == *wanted_name)
					{
						*variant_name = character_variant->casting_name;
						*variant_index = character_variant->model_variant_index;
						has_current_variant = false;
						goto score_actor;
					}
				}
next_option:;
			}
			goto done;
		}
	}
keep_current:
	has_current_variant = true;
score_actor:
	score = vocalization_get_player_weight(actor->unit_index);
	if (has_current_variant)
		score += 1.0f;
done:
	return score;
}

struct s_ai_order_trigger_reference
{
	long inverted : 1;
	dword others : 31;
	short trigger_index;
	short unknown06;
};

struct s_ai_order_transition
{
	short result;
	short combine_mode;
	real delay;
	short value;
	short unknown0a;
	long count;
	s_ai_order_trigger_reference *entries;
};

bool ai_trigger_is_true(short trigger_index, long squad_index, long squad_group_index);

// Tests whether the triggers for a change of orders hold: any of them with combine_mode 0, else all. Each
// trigger may be inverted.
// @retail 0x290d90
bool ai_order_transition_is_triggered(s_ai_order_transition *group, long squad_index, long squad_group_index)
{
	short count = 0;
	short needed;
	if (group->combine_mode == 0)
		needed = 1;
	else
		needed = (short)group->count;
	for (short i = 0; i < group->count; i++)
	{
		s_ai_order_trigger_reference *entry = &group->entries[i];
		if (entry->trigger_index != NONE &&
			ai_trigger_is_true(entry->trigger_index, squad_index, squad_group_index) != (bool)entry->inverted)
		{
			count++;
			if (count >= needed)
				break;
		}
	}
	return count >= needed;
}

struct s_ai_order_transition_list
{
	byte unknown00[0x74];
	long count;
	s_ai_order_transition *groups;
};

struct s_scenario_ai_order_table
{
	byte unknown00[0x244];
	s_ai_order_transition_list *definitions;
};

// The last matching transition supplies the order and delay in ticks. Its dialogue value becomes
// NONE for zero or the value plus 0x6e otherwise. With no match the function returns NONE and
// leaves both outputs untouched.
// @retail 0x290cd0
short ai_order_choose_transition(short index, long squad_index, long squad_group_index, short *ticks, short *value)
{
	s_ai_order_transition_list *definition = &((s_scenario_ai_order_table *)g_scenario)->definitions[index];
	long result = NONE;
	for (short i = 0; i < definition->count; i++)
	{
		s_ai_order_transition *group = &definition->groups[i];
		if (ai_order_transition_is_triggered(group, squad_index, squad_group_index))
		{
			result = group->result;
			if (value)
			{
				short adjusted = group->value;
				*value = adjusted == 0 ? (short)NONE : (short)(adjusted + 0x6e);
			}
			if (ticks)
			{
				*ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * group->delay);
			}
		}
	}
	return (short)result;
}

// Finds a trigger by its name, in upper or lower case. Returns -1 if there is none.
// @retail 0x291790
short ai_trigger_find_by_name(char const *name)
{
	short result = NONE;
	s_scenario_ai_triggers_view *scenario = (s_scenario_ai_triggers_view *)g_scenario;

	if (scenario)
	{
		short i;
		for (i = 0; i < scenario->trigger_count; i++)
		{
			s_ai_trigger *trigger = &((s_scenario_ai_triggers_view *)g_scenario)->triggers[i];
			if (!_strnicmp(trigger->name, name, 0x20))
			{
				result = i;
				break;
			}
		}
	}
	return result;
}

// Tests whether a trigger holds for a squad or a group: any of its conditions with combine_mode 0, else all.
// A trigger with flag 1 that has held once holds from then on.
// @retail 0x290e20
bool ai_trigger_is_true(short trigger_index, long squad_index, long squad_group_index)
{
	bool triggered = false;
	s_ai_trigger *trigger = &((s_scenario_ai_triggers_view *)g_scenario)->triggers[trigger_index];

	if ((trigger->flags & 1) && bit_vector_test((dword const *)g_ai_trigger_latched_flags, trigger_index))
		triggered = true;
	if (!triggered)
	{
		short count = 0;
		short needed;
		short i;
		bool result = false;

		if (trigger->combine_mode == 0)
			needed = 1;
		else
			needed = (short)trigger->condition_count;

		for (i = 0; i < trigger->condition_count; i++)
		{
			s_ai_trigger_condition *condition = &trigger->conditions[i];

			if ((squad_group_index != NONE && ai_group_condition_is_met(condition, squad_group_index, &result)) ||
				(squad_index != NONE && ai_squad_condition_is_met(condition, squad_index, &result)) ||
				(squad_index == NONE && squad_group_index == NONE && ai_squad_condition_is_met(condition, NONE, &result)))
			{
				count++;
				if (count >= needed)
					break;
			}
		}

		if (count >= needed)
		{
			triggered = true;
			if (trigger->flags & 1)
				bit_vector_set((dword *)g_ai_trigger_latched_flags, trigger_index, true);
		}
	}
	return triggered;
}

/* Each scene occupies 0x18 bytes and names the conditions for starting it and the roles to fill. */
struct s_ai_scene_condition
{
	byte flags;
	byte unknown01[3];
	word trigger_index;
	byte unknown06[2];
};

struct s_ai_scene_trigger
{
	short combine_mode;
	byte unknown02[2];
	long condition_count;
	s_ai_scene_condition *conditions;
};

struct s_ai_scene
{
	long name;
	byte flags;
	byte unknown05[3];
	long trigger_count;
	s_ai_scene_trigger *triggers;
	long role_count;
	void *roles;
};

struct s_scenario_ai_scenes_view
{
	byte unknown000[0x170];
	long scene_count;
	s_ai_scene *scenes;
};

/* Each cast occupies 0x8c bytes and has room for ten roles. */
struct s_ai_scene_assignment
{
	long actor_indices[10];
	real scores[10];
	long variant_names[10];
	short variant_indices[10];
};

// Finds the ways to give the roles of a scene, from role_index on, to actors, until there are maximum_count.
// Each call tries the actors for one role and calls itself for the next. The role says which of the three ai
// indices its actor comes from. The reference to the iterator matches the original's code.
// @retail 0x2919e0
void __stdcall ai_scene_enumerate_assignments(s_ai_scene *scene, s_ai_scene_assignment *assignments, short *assignment_count, short maximum_count,
	short role_index, short role_count, long ai_index, long ai_index2, long ai_index3)
{
	s_ai_scene_assignment *assignment = &assignments[*assignment_count];
	s_ai_scene_role *role = &((s_ai_scene_role *)scene->roles)[role_index];
	bool is_last_role = role_index + 1 >= role_count;
	long role_ai_index;
	switch (*(short *)((byte *)role + 4))
	{
	case 0: role_ai_index = ai_index; break;
	case 1: role_ai_index = ai_index2; break;
	case 2: role_ai_index = ai_index3; break;
	default: return;
	}
	if (role_ai_index == NONE)
		return;
	s_ai_actor_iterator actor_iterator;
	s_ai_actor_iterator *iterator = &actor_iterator;
	s_ai_actor_iterator *const &kept = iterator;
	ai_actor_iterator_new(role_ai_index, kept);
	while (ai_actor_iterator_next(&actor_iterator))
	{
		if (*assignment_count >= maximum_count)
			break;
		long variant_name;
		short variant_index;
		real score = ai_scene_score_candidate(actor_iterator.actor_index, role, (s_ai_scene_partial_cast *)assignment, role_index, &variant_name, &variant_index);
		if (score > 0.0f)
		{
			assignment->actor_indices[role_index] = actor_iterator.actor_index;
			assignment->variant_names[role_index] = variant_name;
			assignment->scores[role_index] = score;
			assignment->variant_indices[role_index] = variant_index;
			if (is_last_role)
			{
				++*assignment_count;
				if (*assignment_count >= maximum_count)
					break;
				assignment = &assignments[*assignment_count];
				*assignment = assignments[*assignment_count - 1];
			}
			else
			{
				ai_scene_enumerate_assignments(scene, assignments, assignment_count, maximum_count, role_index + 1, role_count,
					ai_index, ai_index2, ai_index3);
				assignment = &assignments[*assignment_count];
			}
		}
	}
}

/* Casting reads the actor's squad and can change the unit's model variant. */
struct s_ai_scene_actor
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x30 - 0x1c];
	short squad_index;
	byte unknown032[0x888 - 0x32];
};

struct s_ai_scene_unit
{
	long definition_index;
	byte unknown004[0x342 - 4];
	short variant_offset;
};

struct s_ai_scene_unit_variant
{
	long name;
	long variant_label;
};

struct s_ai_scene_model_variant
{
	byte unknown00[0x34];
	long name;
};

struct s_ai_scene_model
{
	byte unknown00[0x50];
	long variant_count;
	s_ai_scene_model_variant *variants;
};

/* Each scene sets its bit after its command script starts successfully. */
extern void *g_ai_scene_started_flags;

long ai_index_resolve_actor(long ai_index);
bool joint_command_script_start(short squad_index, short script_index, long *actor_indices, short count);
void __stdcall ai_scene_enumerate_assignments(s_ai_scene *scene, s_ai_scene_assignment *assignments, short *assignment_count, short maximum_count,
	short role_index, short role_count, long ai_index, long ai_index2, long ai_index3);

/* Starts the named scene with the highest scoring of up to 12 casts from three AI indices.
   A scene needs flag 1 to run again. Only the first trigger group is tested, using the first
   AI index to find the squad or squad group. Flag 1 on a condition reverses its result. */
// @retail 0x291b40
bool ai_scene_try_start(long name, short command_script_index, long ai_index, long ai_index2, long ai_index3)
{
	bool result = false;
	s_scenario_ai_scenes_view *scenario = (s_scenario_ai_scenes_view *)g_scenario;
	short scene_index;

	for (scene_index = 0; scene_index < scenario->scene_count; scene_index++)
	{
		s_ai_scene *scene = &scenario->scenes[scene_index];
		if (scene->name == name)
		{
			s_ai_scene_assignment assignments[12];
			short assignment_count = 0;

			if (!(scene->flags & 1) && (((dword *)g_ai_scene_started_flags)[scene_index >> 5] & (1 << (scene_index & 0x1f))))
				goto done;

			if (scene->trigger_count > 0 && scene->triggers->condition_count > 0)
			{
				s_ai_scene_trigger *trigger = scene->triggers;
				short squad_index = NONE;
				short squad_group_index = NONE;
				bool any = trigger->combine_mode == 0;
				bool all;
				short i;

				switch ((dword)ai_index >> 30)
				{
				case 0:
					squad_index = (short)ai_index;
					break;
				case 1:
					squad_group_index = (short)ai_index;
					break;
				case 2:
				case 3:
				{
					long actor_index = ai_index_resolve_actor(ai_index);
					if (actor_index != NONE)
						squad_index = ((s_ai_scene_actor *)g_actors->data)[actor_index & 0xffff].squad_index;
					break;
				}
				}

				all = !any;
				for (i = 0; i < trigger->condition_count; i++)
				{
					s_ai_scene_condition *condition = &trigger->conditions[i];
					bool holds = ai_trigger_is_true(condition->trigger_index, squad_index, squad_group_index);
					if (condition->flags & 1)
						holds = !holds;
					if (holds)
					{
						if (any)
							goto assign;
					}
					else if (!any)
					{
						goto done;
					}
				}
				if (!all)
					goto done;
			}

		assign:
			ai_scene_enumerate_assignments(scene, assignments, &assignment_count, 12, 0, (short)scene->role_count, ai_index, ai_index2, ai_index3);
			if (assignment_count > 0)
			{
				real best_score = 0.0f;
				short best_index = NONE;
				short j;

				for (j = 0; j < assignment_count; j++)
				{
					real score = 0.0f;
					short k;
					for (k = 0; k < scene->role_count; k++)
						score += assignments[j].scores[k];
					if (score > best_score)
					{
						best_score = score;
						best_index = j;
					}
				}

				if (best_index != NONE)
				{
					// Variant changes persist even if the script fails to start.
					s_ai_scene_assignment *assignment = &assignments[best_index];
					short k;

					for (k = 0; k < scene->role_count; k++)
					{
						s_ai_scene_actor *actor = &((s_ai_scene_actor *)g_actors->data)[assignment->actor_indices[k] & 0xffff];
						s_ai_scene_unit *unit = (s_ai_scene_unit *)object_get(actor->unit_index);
						short variant_index = assignment->variant_indices[k];
						long variant_label = assignment->variant_names[k];
						if (((s_ai_scene_unit_variant *)((byte *)unit + unit->variant_offset))->variant_label != variant_label &&
							variant_label && variant_index != NONE)
						{
							s_ai_scene_model *model = (s_ai_scene_model *)g_tag_instances[*(long *)(g_tag_instances[unit->definition_index & 0xffff].bytes + 0x38) & 0xffff].bytes;
							if (variant_index >= 0 && variant_index < model->variant_count)
							{
								s_ai_scene_unit *written_unit = (s_ai_scene_unit *)object_get(actor->unit_index);
								s_ai_scene_unit_variant *variant = (s_ai_scene_unit_variant *)((byte *)written_unit + written_unit->variant_offset);
								variant->name = model->variants[variant_index].name;
								variant->variant_label = variant_label;
							}
						}
					}

					bool started = joint_command_script_start(scene_index, command_script_index, assignment->actor_indices, (short)scene->role_count);
					result = started;
					if (started)
						((dword *)g_ai_scene_started_flags)[scene_index >> 5] |= 1 << (scene_index & 0x1f);
				}
			}
			goto done;
		}
	}

	done:
	return result;
}

struct s_ai_trigger_player
{
	byte unknown00[0x2c];
	long object_index;
};

struct s_ai_trigger_unit_position
{
	byte unknown00[0x30];
	point3f position;
};

struct s_ai_trigger_object_header
{
	byte unknown00[8];
	s_ai_trigger_unit_position *object;
};

bool trigger_volume_contains_point(long trigger_volume_index, point3f const *point);

/* Tests whether a player's unit is in a trigger volume. The test for all players never succeeds: its result
   starts as false and is only ever combined with "and". */
// @retail 0x291670
bool ai_trigger_has_players_inside(short trigger_volume_index, bool all_players)
{
	bool result = false;
	s_record_pool_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	s_ai_trigger_player *player;
	while ((player = (s_ai_trigger_player *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		bool inside = false;
		if (player->object_index != NONE)
		{
			if (trigger_volume_contains_point(trigger_volume_index, &((s_ai_trigger_object_header *)g_object_headers->data)[player->object_index & 0xffff].object->position))
				inside = true;
		}
		if (all_players)
			result &= inside;
		else if (inside)
		{
			result = inside;
			goto done;
		}
	}
done:
	return result;
}

/* These tests precede inversion. The condition type selects the test.
   0, 1: at least, at most count_or_tick_limit units
   2, 3: average health at least, at most value_threshold
   4: a member tracking a prop has alert level 7 or more
   5: the orders are older than count_or_tick_limit ticks
   6: never
   7, 8: the script returns true, false
   9, 10: any player or all players in the volume (the all-player test always returns false)
   11, 12: highest alert level among members tracking props at least, at most count_or_tick_limit
   13: all members are in position
   14: all members are in vehicles
   15: a member has seen a player
   16, 17: at least, at most count_or_tick_limit units in combat
   18: a player is less than value_threshold world units from a member
   19: no recorded player shot or more than value_threshold seconds since the last one
   20: the game can be saved */
struct s_ai_trigger_condition_parameters
{
	short condition_type;
	short squad_index;
	short squad_group_index;
	short count_or_tick_limit;
	real value_threshold;
	short trigger_volume_index;
	byte field_e[0x22];
	short script_index;
	short field_32;
	byte is_inverted;
};

struct s_ai_trigger_squad_state
{
	byte field_0[2];
	short state_flags;
	byte field_4[6];
	short unit_count;
	byte field_c[4];
	real average_vitality;
	short field_14;
	short combatant_count;
	byte field_18[0xe];
	signed char maximum_alert_level;
	byte field_27[5];
	long order_start_time;
};

bool squad_is_in_position(long squad_index);
bool squad_is_fully_mounted(long squad_index);
long hs_evaluate_expression_immediately(long expression_index);
bool ai_has_player_in_range(long ai_index, real distance);
bool checkpoint_can_save(void);
long game_time_seconds_to_ticks(real seconds);

// Tests one condition for a squad, or for the squad or group that the condition itself names. The types that
// look at the members are false while the squad lacks flag 4, even if inverted. result is set to
// true when the condition needs a trigger volume and names none.
// @retail 0x290f60
bool ai_squad_condition_is_met(s_ai_trigger_condition *condition, long tested_squad_index, bool *result)
{
	s_ai_trigger_condition_parameters *parameters = (s_ai_trigger_condition_parameters *)condition;
	bool is_met = false;
	if (parameters->squad_index != NONE)
		tested_squad_index = parameters->squad_index;
	else if (parameters->squad_group_index != NONE)
		return ai_group_condition_is_met(condition, NONE, result);
	s_ai_trigger_squad_state *squad = tested_squad_index != NONE ? (s_ai_trigger_squad_state *)(g_squads->data + (tested_squad_index & 0xffff) * 0x98) : NULL;
	switch (parameters->condition_type)
	{
	case 0: case 1: case 2: case 3: case 4: case 6:
	case 11: case 12: case 13: case 14: case 15: case 16: case 17: case 18:
		if (!squad || !(squad->state_flags & 4))
			goto done;
		break;
	}
	switch (parameters->condition_type)
	{
	case 0:
		if (squad && squad->unit_count >= parameters->count_or_tick_limit)
			is_met = true;
		else
			is_met = false;
		break;
	case 1:
		if (squad && squad->unit_count <= parameters->count_or_tick_limit)
			is_met = true;
		else
			is_met = false;
		break;
	case 2:
		if (squad && squad->average_vitality >= parameters->value_threshold)
			is_met = true;
		else
			is_met = false;
		break;
	case 3:
		if (squad && squad->average_vitality <= parameters->value_threshold)
			is_met = true;
		else
			is_met = false;
		break;
	case 4:
		if (squad && (squad->state_flags & 0x10))
			is_met = true;
		else
			is_met = false;
		break;
	case 5:
		if (squad && g_game_time_globals->game_time > squad->order_start_time + parameters->count_or_tick_limit)
			is_met = true;
		else
			is_met = false;
		break;
	case 6:
		break;
	case 7:
		if (squad && parameters->script_index != NONE)
		{
			s_ai_trigger_script_entry *script = &((s_scenario_ai_order_scripts *)g_scenario)->scripts[parameters->script_index];
			g_ai_script_context_squad = tested_squad_index & 0xffff;
			long script_result = hs_evaluate_expression_immediately(script->root_expression_index);
			is_met = *(bool *)&script_result;
		}
		else
			is_met = false;
		break;
	case 8:
		if (squad && parameters->script_index != NONE)
		{
			s_ai_trigger_script_entry *script = &((s_scenario_ai_order_scripts *)g_scenario)->scripts[parameters->script_index];
			g_ai_script_context_squad = tested_squad_index & 0xffff;
			long script_result = hs_evaluate_expression_immediately(script->root_expression_index);
			is_met = !*(bool *)&script_result;
		}
		else
			is_met = false;
		break;
	case 9:
		if (parameters->trigger_volume_index != NONE)
			is_met = ai_trigger_has_players_inside(parameters->trigger_volume_index, false);
		else
			*result = true;
		break;
	case 10:
		if (parameters->trigger_volume_index != NONE)
			is_met = ai_trigger_has_players_inside(parameters->trigger_volume_index, true);
		else
			*result = true;
		break;
	case 11:
		if (squad)
			is_met = squad->maximum_alert_level >= parameters->count_or_tick_limit;
		break;
	case 12:
		if (squad)
			is_met = squad->maximum_alert_level <= parameters->count_or_tick_limit;
		break;
	case 13:
		if (tested_squad_index != NONE)
			is_met = squad_is_in_position(tested_squad_index);
		break;
	case 14:
		if (tested_squad_index != NONE)
			is_met = squad_is_fully_mounted(tested_squad_index);
		break;
	case 15:
		if (squad)
			is_met = (squad->state_flags & 8) != 0;
		break;
	case 16:
		if (squad)
			is_met = squad->combatant_count >= parameters->count_or_tick_limit;
		break;
	case 17:
		if (squad)
			is_met = squad->combatant_count <= parameters->count_or_tick_limit;
		break;
	case 18:
		if (squad)
			is_met = ai_has_player_in_range(tested_squad_index & 0xffff, parameters->value_threshold);
		break;
	case 19:
	{
		long current_time;
		if (g_ai_shared_state->last_player_shot_time == NONE || (current_time = g_game_time_globals->game_time, current_time - g_ai_shared_state->last_player_shot_time > game_time_seconds_to_ticks(parameters->value_threshold)))
			is_met = true;
		else
			is_met = false;
		break;
	}
	case 20:
		is_met = checkpoint_can_save();
		break;
	default:
		is_met = false;
		break;
	}
	if (parameters->is_inverted & 1)
		is_met = !is_met;
done:
	return is_met;
}

struct s_ai_trigger_group_state
{
	byte field_0[0x18];
	long order_start_time;
	byte field_1c[7];
	bool is_initialized;
	short unit_count;
	byte field_26[2];
	bool is_on_high_alert;
	byte field_29[3];
	short combatant_count;
	byte field_2e[2];
	real average_vitality;
	short maximum_alert_level;
	byte field_36[2];
};

// Does the same for a squad group. Types 13 and 14 must hold for every squad in the group, type 15 for one of
// them. The parameters are read through references to match the original's code.
// @retail 0x2912c0
bool __stdcall ai_group_condition_is_met(s_ai_trigger_condition *condition, long tested_group_index, bool *result)
{
	bool is_met = false;
	s_ai_trigger_condition *const *condition_reference = &condition;
	long const *group_index_reference = &tested_group_index;
	bool *const *result_reference = &result;
	s_ai_trigger_condition_parameters *parameters = (s_ai_trigger_condition_parameters *)*condition_reference;
	if (parameters->squad_index != NONE)
		return ai_squad_condition_is_met(*condition_reference, NONE, *result_reference);
	long group_index = parameters->squad_group_index != NONE ? parameters->squad_group_index : *group_index_reference;
	s_ai_trigger_group_state *group = (s_ai_trigger_group_state *)squad_group_get(group_index);
	switch (parameters->condition_type)
	{
	case 0: case 1: case 2: case 3: case 4: case 6:
	case 11: case 12: case 13: case 14: case 15: case 16: case 17: case 18:
		if (!group || !group->is_initialized)
			goto done;
		break;
	}
	s_squad_group_iterator iterator;
	switch (parameters->condition_type)
	{
	case 0: is_met = group->unit_count >= parameters->count_or_tick_limit; break;
	case 1: is_met = group->unit_count <= parameters->count_or_tick_limit; break;
	case 2: is_met = group->average_vitality >= parameters->value_threshold; break;
	case 3: is_met = group->average_vitality <= parameters->value_threshold; break;
	case 4: is_met = group->is_on_high_alert; break;
	case 5: is_met = g_game_time_globals->game_time > group->order_start_time + parameters->count_or_tick_limit; break;
	case 6: break;
	case 7:
		if (parameters->script_index != NONE)
		{
			s_ai_trigger_script_entry *script = &((s_scenario_ai_order_scripts *)g_scenario)->scripts[parameters->script_index];
			g_ai_script_context_squad = (group_index & 0xffff) | 0x40000000;
			long true_test_result = hs_evaluate_expression_immediately(script->root_expression_index);
			is_met = *(bool *)&true_test_result;
		}
		else
			is_met = false;
		break;
	case 8:
		if (parameters->script_index != NONE)
		{
			s_ai_trigger_script_entry *script = &((s_scenario_ai_order_scripts *)g_scenario)->scripts[parameters->script_index];
			g_ai_script_context_squad = (group_index & 0xffff) | 0x40000000;
			long false_test_result = hs_evaluate_expression_immediately(script->root_expression_index);
			is_met = !*(bool *)&false_test_result;
		}
		else
			is_met = false;
		break;
	case 9:
		if (parameters->trigger_volume_index != NONE) is_met = ai_trigger_has_players_inside(parameters->trigger_volume_index, false);
		else **result_reference = true;
		break;
	case 10:
		if (parameters->trigger_volume_index != NONE) is_met = ai_trigger_has_players_inside(parameters->trigger_volume_index, true);
		else **result_reference = true;
		break;
	case 11: if (group) is_met = group->maximum_alert_level >= parameters->count_or_tick_limit; break;
	case 12: if (group) is_met = group->maximum_alert_level <= parameters->count_or_tick_limit; break;
	case 13:
		if (group_index != NONE)
		{
			squad_group_begin_subtree_walk(&iterator, group_index);
			is_met = true;
			while (is_met && squad_group_advance_subtree_cursor(&iterator))
				is_met &= squad_is_in_position(iterator.squad_index);
		}
		break;
	case 14:
		if (group_index != NONE)
		{
			squad_group_begin_subtree_walk(&iterator, group_index);
			is_met = true;
			while (is_met && squad_group_advance_subtree_cursor(&iterator))
				is_met &= squad_is_fully_mounted(iterator.squad_index);
		}
		break;
	case 15:
		if (group_index != NONE)
		{
			squad_group_begin_subtree_walk(&iterator, group_index);
			is_met = false;
			s_squad_datum *squad;
			while ((squad = squad_group_advance_subtree_cursor(&iterator)) != NULL)
				if (*((byte *)squad + 2) & 8) { is_met = true; break; }
		}
		break;
	case 16: if (group) is_met = group->combatant_count >= parameters->count_or_tick_limit; break;
	case 17: if (group) is_met = group->combatant_count <= parameters->count_or_tick_limit; break;
	case 18:
		if (group) is_met = ai_has_player_in_range((group_index & 0xffff) | 0x40000000, parameters->value_threshold);
		break;
	case 19:
	{
		long current_time;
		is_met = g_ai_shared_state->last_player_shot_time == NONE || (current_time = g_game_time_globals->game_time, current_time - g_ai_shared_state->last_player_shot_time > game_time_seconds_to_ticks(parameters->value_threshold));
		break;
	}
	case 20: is_met = checkpoint_can_save(); break;
	default: is_met = false; break;
	}
	if (parameters->is_inverted & 1) is_met = !is_met;
done:
	return is_met;
}
