/* The ai references that scripts pass to the game, and the script functions that act on them. An ai index
   names a squad, a squad group, an actor or a starting location. The iterators here walk the actors or the
   squads that it names. */

#ifndef AI_SCRIPT_COMMANDS_H
#define AI_SCRIPT_COMMANDS_H

#include "base_definitions.h"
#include "squads.h"

/* Actor and starting location references select at most one actor. Squad groups include their subgroups. */
struct s_ai_actor_iterator
{
	long squad_index;
	long squad_group_index;
	long actor_index;
	bool single_actor;
	s_squad_actor_iterator squad_member_iterator;
	s_squad_group_iterator group_iterator;
};

/* The type of an ai index, in its top two bits. The low 16 bits hold the index of the squad, group, actor or
   starting location; for a location, bits 16 to 29 hold its squad. */
enum
{
	_ai_index_type_squad = 0,
	_ai_index_type_squad_group,
	_ai_index_type_actor,
	_ai_index_type_starting_location
};

inline long ai_index_get_type(long ai_index)
{
	return (dword)ai_index >> 30;
}

/* Only squad and squad group references yield squads. Actor and starting location references yield none. */
struct s_ai_squad_iterator
{
	s_squad_group_iterator group_iterator;
	long squad_group_index;
	long squad_index;
	long next_squad_index;
};

void ai_squad_iterator_new(long ai_index, s_ai_squad_iterator *iterator);

/* Some callers use this inline form of ai_squad_iterator_new to match the original's code. */
inline void ai_squad_iterator_new_inline(s_ai_squad_iterator *iterator, long ai_index)
{
	if (ai_index_get_type(ai_index) == _ai_index_type_squad_group)
	{
		long squad_group_index = ai_index & 0xffff;
		iterator->squad_group_index = squad_group_index;
		squad_group_begin_subtree_walk(&iterator->group_iterator, squad_group_index);
	}
	else if (ai_index_get_type(ai_index) == _ai_index_type_squad)
	{
		iterator->squad_group_index = NONE;
		iterator->next_squad_index = ai_index & 0xffff;
	}
	else
	{
		iterator->squad_group_index = NONE;
		iterator->next_squad_index = NONE;
	}
}

/* The next squad, or NULL at the end; squad_index of the iterator holds its index. The iterator is read
   through a reference to its pointer to match the original's code. */
inline s_squad_datum *ai_squad_iterator_next(s_ai_squad_iterator *squad_cursor)
{
	s_ai_squad_iterator *const *iterator_reference = &squad_cursor;
	s_ai_squad_iterator *iterator = *iterator_reference;
	s_squad_datum *squad = NULL;
	if (iterator->squad_group_index == NONE)
	{
		if (iterator->next_squad_index != NONE)
		{
			iterator->squad_index = iterator->next_squad_index;
			iterator->next_squad_index = NONE;
			squad = squad_get(iterator->squad_index);
		}
	}
	else
	{
		squad = squad_group_advance_subtree_cursor(&iterator->group_iterator);
		iterator->squad_index = iterator->group_iterator.squad_index;
	}
	return squad;
}

void ai_actor_iterator_new(long ai_index, s_ai_actor_iterator *iterator);
s_actor_datum *ai_actor_iterator_next(s_ai_actor_iterator *iterator);

long ai_index_resolve_actor(long ai_index);
long ai_find_starting_location_vehicle(long ai_index);
long ai_get_unit_actor_reference(long object_index);
void ai_detach_list_actors(long list_index);
void ai_set_death_prevention(long ai_index, bool flag);
bool ai_is_at_vitality_floor(long ai_index);
void ai_set_units_ignored(long list_index, bool flag);
void ai_set_target_priority_bonus(long list_index, bool flag);
void ai_set_cleanup_eligibility(long ai_index, bool flag);
void ai_suppress_squad_hearing(long ai_index, bool flag);
void ai_set_perception_suppressed(long ai_index, bool flag);
void ai_reveal_object_to_squad(long ai_index, long object_index);
void ai_set_close_approach(long ai_index, bool flag);
long ai_get_population_statistics(long ai_index, short mode, long *actor_count, real *average_vitality);
void ai_create_team_alliance(short team_a, short team_b);
void ai_load_vehicle(long ai_index, long vehicle_index, long filter_range, bool load);
void ai_exit_vehicles(long ai_index, long filter_range);
void ai_squads_set_always_active(long ai_index, bool flag);
void ai_set_aggressive_pursuit(long ai_index, bool value);
void ai_set_unassigned_actor_flag(long unit_index, bool flag);
short ai_get_spawn_count(long ai_index);
long ai_find_current_transport(long ai_index);
bool ai_set_seat_reserved(long vehicle_index, long seat_label, bool flag);
bool ai_set_all_seats_reserved(long vehicle_index, bool flag);
short ai_get_maximum_alertness(long ai_index);
real ai_play_sound_and_wait(long actor_index, long script_index, long name, long sound_index, real scale, real pitch);
bool ai_request_cover_pose(long ai_index);
void ai_enqueue_command_script(long ai_index, short script_index);
void ai_push_command_script(long ai_index, short script_index);
void ai_replace_command_scripts(long ai_index, short script_index);
bool joint_command_script_start_pair(short script_index, long ai_index0, long ai_index1);
bool joint_command_script_start_trio(short script_index, long ai_index0, long ai_index1, long ai_index2);
void joint_command_script_select_role(long role_name);
bool ai_is_command_script_running(long ai_index, long name_index);
bool ai_has_command_script_queued(long ai_index, long name_index);
short ai_command_script_count(long ai_index);
void command_script_approach_object(long object_index, real a, real b, real c);
void command_script_approach_nearest_player(real a, real b, real c);

#endif
