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
void ai_set_death_prevention(long ai_index, bool prevent_death);
bool ai_is_at_vitality_floor(long ai_index);
void ai_set_units_ignored(long list_index, bool ignore);
void ai_set_target_priority_bonus(long list_index, bool give_bonus);
void ai_set_cleanup_eligibility(long ai_index, bool allow_cleanup);
void ai_suppress_squad_hearing(long ai_index, bool is_deaf);
void ai_set_blindness(long ai_index, bool is_blind);
void ai_reveal_object_to_squad(long ai_index, long object_index);
void ai_set_close_approach(long ai_index, bool allow_approach);
long ai_get_population_statistics(long ai_index, short population_mode, long *actor_count, real *average_vitality);
void ai_create_team_alliance(short team_a, short team_b);
void ai_load_vehicle(long ai_index, long vehicle_index, long filter_range, bool immediate);
void ai_exit_vehicles(long ai_index, long filter_range);
void ai_squads_set_always_active(long ai_index, bool always_active);
void ai_set_aggressive_pursuit(long ai_index, bool enable);
void ai_set_unassigned_actor_flag(long unit_index, bool enabled);
short ai_get_spawn_count(long ai_index);
long ai_find_current_transport(long ai_index);
bool ai_set_seat_reserved(long vehicle_index, long seat_label, bool block_seat);
bool ai_set_all_seats_reserved(long vehicle_index, bool block_seats);
short ai_get_maximum_alertness(long ai_index);
real ai_play_sound_and_wait(long actor_index, long script_index, long label, long sound_index, real scale, real pitch);
bool ai_request_cover_pose(long ai_index);
void ai_enqueue_command_script(long ai_index, short script_index);
void ai_push_command_script(long ai_index, short script_index);
void ai_replace_command_scripts(long ai_index, short script_index);
bool joint_command_script_start_pair(short script_index, long first_ai_index, long second_ai_index);
bool joint_command_script_start_trio(short script_index, long first_ai_index, long second_ai_index, long third_ai_index);
void joint_command_script_select_role(long role_name);
bool ai_is_command_script_running(long ai_index, long name_index);
bool ai_has_command_script_queued(long ai_index, long name_index);
short ai_command_script_count(long ai_index);
void command_script_approach_object(long object_index, real stop_distance, real acquisition_radius, real follow_radius);
void command_script_approach_nearest_player(real stop_distance, real acquisition_radius, real follow_radius);

/* Kills the units and swarms of the selected actors, silently if requested. Their actors are released,
   except the one that is being updated. */
void __fastcall ai_kill_selected_actors(long ai_index, bool silent);

/* Spawns the squads an ai index names, or one actor at a starting location, and records what was spawned
   last: the ai index, or for a starting location its squad. */
void __fastcall ai_spawn_selection(long ai_index);

/* Moves the actors and vehicles an ai index names into a squad. Unassigned actors that wait to join one of
   the named squads again wait for the new squad instead. */
void __fastcall ai_transfer_to_squad(long ai_index, long squad_index);

/* Spawns the squads an ai index names and loads their actors and vehicles into the vehicles of another
   squad. Does nothing unless squad_ai_index names a squad. */
void __fastcall ai_spawn_aboard_transports(long ai_index, long squad_ai_index);

/* Starts or stops active camouflage on the units of the selected actors. */
void __fastcall ai_set_active_camouflage(long ai_index, bool enable);

/* Returns the stored combatant count for a squad or group, counting swarm creatures individually. An actor
   or starting location returns 1 if the resolved actor is in combat and 0 otherwise. */
short __fastcall ai_get_combatant_count(long ai_index);

/* Stops the thinking of the actors an ai index names, or starts it again. */
void __fastcall ai_set_actors_braindead(long ai_index, bool stop_thinking);

/* Stops or restarts thinking for actors controlling listed units and their immediate unit children. */
void __fastcall ai_set_list_braindead(long list_index, bool stop_thinking);

/* Gives an order of the scenario to a squad or squad group. An ai index of any type but squad is taken as
   a group. */
void __fastcall ai_assign_orders(long ai_index, short order_index);

/* Gives a unit an actor of the squad's character and puts that actor into the squad. */
void __fastcall ai_attach_unit_to_squad(long unit_index, long squad_index);

/* Assigns an actor from the squad to each unit in a script object list. */
void __fastcall ai_attach_list_to_squad(long list_index, long squad_index);

/* Sets the team of the squads an ai index names, of their actors and of the units and swarms of these.
   Does nothing for an actor or a starting location. */
void __fastcall ai_set_squad_team(long ai_index, short team);

/* Whether the trigger with a given name holds for the squad or squad group an ai index names. False if
   there is no such trigger or the index is of another type. */
bool __fastcall ai_named_trigger_is_true(char const *name, long ai_index);

/* Restores the health and shield of the actors' units, and tops up the grenades of their current type to a
   random count within the limits of their character. */
void __fastcall ai_restore_vitality_and_grenades(long ai_index);

/* Makes the first actor an ai index names speak a line, and returns its length in ticks of a thirtieth of
   a second. */
short __fastcall ai_play_vocalization(long ai_index, long line_name);

short __fastcall ai_speak_to_player(long ai_index, long line_name);

/* Returns the nearest player unit among references in state 1 or higher, including remembered players. If
   none qualifies, compares player unit markers to the actor's head. Returns NONE if no unit is found. */
long __fastcall actor_find_player_to_watch(long actor_index);

/* Creates the flock with the given name if it belongs to the loaded level section. */
bool __fastcall flock_create_by_name(long name);

/* Returns true if any player unit's bounds center is strictly closer than distance to a selected actor. */
bool __fastcall ai_has_player_in_range(long ai_index, real distance);

/* Sends the actor of the current command script to the nearest point of the set in the reference. The
   point in the reference does not matter. */
void __fastcall command_script_move_to_nearest(long point_reference);

/* Moves the current actor's unit, with everything it is attached to, to a script point and turns it
   towards another point. */
void __fastcall command_script_teleport_actor(long point_reference, long facing_point_reference);

#endif
