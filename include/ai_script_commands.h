/* Scripts select actors by squad, squad group, actor or starting location. They can spawn and
   direct units, change what actors perceive and queue orders for individuals or groups.
   Start with s_ai_actor_iterator and s_ai_squad_iterator to see what each selection yields.
   Scenes assign actors to named roles in a shared command script. See s_ai_scene_role
   and joint_command_script_select_role. */

#ifndef AI_SCRIPT_COMMANDS_H
#define AI_SCRIPT_COMMANDS_H

#include "base_definitions.h"
#include "squads.h"

struct s_ai_scene_trigger;

/* A scene gives each named role to an actor from one of the script's three AI arguments.
   An empty dialogue list lets the actor keep its own voice. */
struct s_ai_scene_role
{
	long name;
	short ai_argument_index;
	byte unknown06[2];
	long dialogue_name_count;
	long *dialogue_names;
};

CHECK_SIZE(s_ai_scene_role, 0x10);
CHECK_OFFSET(s_ai_scene_role, ai_argument_index, 4);

struct s_ai_scene
{
	long name;
	dword flags;
	long trigger_count;
	s_ai_scene_trigger *triggers;
	long role_count;
	s_ai_scene_role *roles;
};

CHECK_SIZE(s_ai_scene, 0x18);
CHECK_OFFSET(s_ai_scene, roles, 0x14);

/* The top two bits select the reference type. The low word selects the squad, group, actor or
   starting location. For a location, bits 16 to 29 select its squad. */
enum
{
	_ai_index_type_squad = 0,
	_ai_index_type_squad_group,
	_ai_index_type_actor,
	_ai_index_type_starting_location
};

enum
{
	k_ai_index_type_shift = 30,
	k_ai_index_value_mask = 0xffff
};

enum
{
	_population_all_units = 0,
	_population_swarm_creatures = 1,
	_population_nonswarm_units = 2
};

/* Actor and starting location references select at most one actor. Squad groups include their subgroups. */
struct s_ai_actor_iterator
{
	long squad_index;
	long squad_group_index;
	long actor_index; /* resolved actor or current squad member, NONE if absent */
	bool single_actor; /* cleared after the first attempt to return the resolved actor */
	s_squad_actor_iterator squad_member_iterator;
	s_squad_group_iterator group_iterator;
};

/* Only squad and squad group references yield squads. Actor and starting location references yield none. */
struct s_ai_squad_iterator
{
	s_squad_group_iterator group_iterator;
	long squad_group_index;
	long squad_index;
	long next_squad_index; /* a single squad, then NONE. Groups use group_iterator instead. */
};

/* Returns the kind of selection encoded in the two high bits of an AI index. */
inline long ai_index_get_type(long ai_index)
{
	return (dword)ai_index >> k_ai_index_type_shift;
}

void ai_squad_iterator_new(long ai_index, s_ai_squad_iterator *iterator);

/* Start a walk through one squad or all squads in a group and its subgroups.
   Other selections yield no squads. Some callers use this inline form of
   ai_squad_iterator_new to match the original's code. */
inline void ai_squad_iterator_new_inline(s_ai_squad_iterator *iterator, long ai_index)
{
	if (ai_index_get_type(ai_index) == _ai_index_type_squad_group)
	{
		long squad_group_index = ai_index & k_ai_index_value_mask;
		iterator->squad_group_index = squad_group_index;
		squad_group_begin_subtree_walk(&iterator->group_iterator, squad_group_index);
	}
	else if (ai_index_get_type(ai_index) == _ai_index_type_squad)
	{
		iterator->squad_group_index = NONE;
		iterator->next_squad_index = ai_index & k_ai_index_value_mask;
	}
	else
	{
		iterator->squad_group_index = NONE;
		iterator->next_squad_index = NONE;
	}
}

/* The next squad, or NULL at the end. squad_index of the iterator holds its index. The iterator is read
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

/* Return the next actor and set actor_index, or return NULL at the end. */
s_actor_datum *ai_actor_iterator_next(s_ai_actor_iterator *iterator);

/* Return the current handle for an actor slot or the first squad member with the starting
   location's name. An actor reference must name an occupied slot. The lookup does not check
   occupancy. Other selections and unmatched starting locations give NONE. */
long ai_index_resolve_actor(long ai_index);

/* Return the first squad vehicle with the starting location's name, or NONE. */
long ai_find_starting_location_vehicle(long ai_index);

/* Return the unit's actor as a script reference. Without one, return the script's empty reference
   (starting location 999 of squad 999). */
long ai_get_unit_actor_reference(long object_index);

/* Release the actors controlling the listed objects. */
void ai_detach_list_actors(long list_index);

/* Apply death protection to the selected units and every creature in selected swarms. */
void ai_set_death_prevention(long ai_index, bool prevent_death);

/* True if every unit or creature has death protection and body vitality at most 0.0002. An empty selection passes. */
bool ai_is_at_vitality_floor(long ai_index);

/* Change whether AI ignores the listed units or gives them higher priority as targets.
   Both commands skip nonunits. */
void ai_set_units_ignored(long list_index, bool ignore);
void ai_set_target_priority_bonus(long list_index, bool give_bonus);

/* Allow or prevent automatic removal of the selected actors. Only enabling removal marks their
   clumps for review. A clump is a group of actors that share a list of targets. Cleanup waits
   until the clump has lost contact with players for over ten seconds or has had no contact.
   It spares awake actors if a player is close or can see them. Sleeping actors skip this test. */
void ai_set_cleanup_eligibility(long ai_index, bool allow_cleanup);

/* Change hearing for whole squads while AI is active. Individual selections have no effect. */
void ai_suppress_squad_hearing(long ai_index, bool is_deaf);

/* Make the selected squads or a single actor blind, or let them see again.
   A single actor can change even while AI is inactive. Squad changes require active AI. */
void ai_set_blindness(long ai_index, bool is_blind);

/* Reveal the object for five seconds to squad members who already track it.
   Only a squad selection qualifies. */
void ai_reveal_object_to_squad(long ai_index, long object_index);

/* Enable or disable the behavior that lets each selected actor approach a target
   and adjust its spacing at close range. */
void ai_set_close_approach(long ai_index, bool allow_approach);

/* Return the unit count for population_mode. A single actor must have a unit and counts once in any mode.
   For squads, the mode counts all units, swarm creatures only or units outside swarms.
   Each living swarm creature counts as one unit. The optional actor count and mean vitality include
   all actors in every mode. Each swarm counts as one actor. Its vitality is the fraction of its
   original creatures still alive. An empty selection averages zero. */
long ai_get_population_statistics(long ai_index, short population_mode, long *actor_count, real *average_vitality);

/* Create or renew a team alliance in campaign. Do nothing if either team is NONE.
   Only alliances with the player team can break over incidents. */
void ai_create_team_alliance(short team_a, short team_b);

/* Offer empty seats to the first 64 selected actors who are not already riding this vehicle.
   Actors already boarding choose last. Within each group the nearest actor chooses first.
   Immediate boarding skips the approach and entry animation.
   For loading and exiting, the low word of filter_range selects the first scenario seat filter.
   The high word gives the number of filters. NONE allows any seat. */
void ai_load_vehicle(long ai_index, long vehicle_index, long filter_range, bool immediate);

/* Ask selected riders in matching seats to leave. NONE matches all seats. */
void ai_exit_vehicles(long ai_index, long filter_range);

/* Sets whether selected squads stay active outside active clusters. A cluster is a region
   of the level that the game can activate separately. This command requires active AI. */
void ai_squads_set_always_active(long ai_index, bool always_active);

/* Change pursuit for each selected actor. For a nonswarm actor, a change also updates the unit's
   pursuit flag and clears the actor's record of having triggered pursuit. */
void ai_set_aggressive_pursuit(long ai_index, bool enable);

/* Set or clear unassigned_actor_flag on the unit's actor if it is on the unassigned list.
   Leaving the list clears the flag. */
void ai_set_unassigned_actor_flag(long unit_index, bool enabled);

/* Return the low 16 bits of the sum of the selected squads' spawn counts.
   Individual selections return zero. */
short ai_get_spawn_count(long ai_index);

/* Return the vehicle to which the actor's unit is directly attached, or NONE if there is no such vehicle.
   If the actor or starting location resolves, the caller must ensure the actor has a unit.
   Squads, squad groups and unresolved selections return NONE. */
long ai_find_current_transport(long ai_index);

/* Block or reopen the first matching vehicle seat and return true if one is found.
   Search for the label on the vehicle and on vehicles attached by the model variant. */
bool ai_set_seat_reserved(long vehicle_index, long seat_label, bool block_seat);

/* Block or reopen all seats on each vehicle in the collected list and return true unless vehicle_index is NONE.
   An empty seat list still counts as success. */
bool ai_set_all_seats_reserved(long vehicle_index, bool block_seats);

/* Return the highest alert level among the selected actors, or zero if there are none. */
short ai_get_maximum_alertness(long ai_index);

/* Play the sound on the actor's unit with sound_scale clamped to [0, 1]. Return its duration in
   seconds times wait_scale, or zero if playback fails. The script waits for the scaled duration
   rounded to ticks. A negative tick count never expires. If command_script_instance_index is NONE,
   the low 16 bits of the tick count give a signed delay. It extends the actor's firing delay
   only if it exceeds the current delay. */
real ai_play_sound_and_wait(
	long actor_index, long command_script_instance_index, long label,
	long sound_index, real wait_scale, real sound_scale);

/* Return true if the selection resolves to one actor and its peeking unit accepts the request
   to return to the cover pose that matches its peek. */
bool ai_request_cover_pose(long ai_index);

/* The queue commands take a script definition. Each queue entry is a separate instance. */
/* Append to each selected actor's queue. */
void ai_enqueue_command_script(long ai_index, short script_index);

/* Interrupt the current order by putting the script first. */
void ai_push_command_script(long ai_index, short script_index);

/* Replace each selected actor's queue with this script. If an actor's own script requests
   the replacement, append the new script and mark the old ones for removal at the next queue
   update. The actor loses the old scripts even if the replacement fails. */
void ai_replace_command_scripts(long ai_index, short script_index);

/* Return true if the first actor from each selection is found and the shared command script
   record and thread are created. The call can succeed even if no actor gets the script. */
bool joint_command_script_start_pair(short script_index, long first_ai_index, long second_ai_index);
bool joint_command_script_start_trio(
	short script_index, long first_ai_index, long second_ai_index, long third_ai_index);

/* Make the actor in the named scene role lead the current joint script.
   An unknown role leaves the leader unchanged. If the role exists but its
   participant's script is gone, the joint script ends. */
void joint_command_script_select_role(long role_name);

/* Return true if any selected actor has this command script as its active script.
   The script can be active before its thread runs. Supply the script definition
   index, distinct from the index of each copy in g_command_scripts. */
bool ai_is_command_script_running(long ai_index, long script_definition_index);

/* Return true if any selected actor has the script in its queue, including the active script. */
bool ai_has_command_script_queued(long ai_index, long script_definition_index);

/* Count one actor's scripts, including the active one. Return zero for squads, groups or no actor. */
short ai_command_script_count(long ai_index);

/* In the current script, approach within stop_distance. NONE selects the nearest player. Distances are
   in world units. Acquire within acquisition_radius and measure follow_radius from the arrival point. */
void command_script_approach_object(long object_index, real stop_distance, real acquisition_radius, real follow_radius);

/* Approach the nearest player using the same distances and wait for arrival or loss of the target.
   The actor looks and aims at the player once it finds one in range. */
void command_script_approach_nearest_player(real stop_distance, real acquisition_radius, real follow_radius);

/* Request death for the selected actors' units and swarms, silently if requested.
   Release each actor immediately except the one being updated. */
void __fastcall ai_kill_selected_actors(long ai_index, bool silent);

/* Spawns the squads an AI index names, or one actor at a starting location, and records the selection.
   For a starting location it records the squad. */
void __fastcall ai_spawn_selection(long ai_index);

/* Moves the actors and vehicles an AI index names into a squad. Unassigned actors that wait to join one of
   the named squads again wait for the new squad instead. */
void __fastcall ai_transfer_to_squad(long ai_index, long squad_index);

/* Spawns the squads an AI index names and loads their actors and vehicles into the vehicles of another
   squad. Does nothing unless squad_ai_index names a squad. */
void __fastcall ai_spawn_aboard_transports(long ai_index, long squad_ai_index);

/* Starts or stops active camouflage on the units of the selected actors. */
void __fastcall ai_set_active_camouflage(long ai_index, bool enable);

/* Returns the stored combatant count for a squad or group, counting swarm creatures individually. An actor
   or starting location returns 1 if the resolved actor is in combat and 0 otherwise. */
short __fastcall ai_get_combatant_count(long ai_index);

/* Stops the thinking of the actors an AI index names, or starts it again. */
void __fastcall ai_set_actors_braindead(long ai_index, bool stop_thinking);

/* Stops or restarts thinking for actors controlling listed units and their immediate unit children. */
void __fastcall ai_set_list_braindead(long list_index, bool stop_thinking);

/* Gives an order of the scenario to a squad or squad group. An AI index of any type but squad is taken as
   a group. */
void __fastcall ai_assign_orders(long ai_index, short order_index);

/* Create an actor for the unit using the squad's character and add it to the squad.
   Do nothing if AI is inactive or the squad has no character. */
void __fastcall ai_attach_unit_to_squad(long unit_index, long squad_index);

/* Create an actor for each listed unit using the squad's character and add it to the squad.
   Do nothing if AI is inactive or the squad has no character. */
void __fastcall ai_attach_list_to_squad(long list_index, long squad_index);

/* Sets the team of the squads an AI index names, of their actors and of the units and swarms of these.
   Does nothing for an actor or a starting location. */
void __fastcall ai_set_squad_team(long ai_index, short team);

/* Whether the trigger with a given name holds for the squad or squad group an AI index names. False if
   there is no such trigger or the index is of another type. */
bool __fastcall ai_named_trigger_is_true(char const *name, long ai_index);

/* Restores the health and shield of the actors' units, and tops up the grenades of their current type to a
   random count within the limits of their character. */
void __fastcall ai_restore_vitality_and_grenades(long ai_index);

/* Makes the first actor an AI index names speak a line, and returns its length in ticks of a thirtieth of
   a second. */
short __fastcall ai_play_vocalization(long ai_index, long line_name);

/* Make the first selected actor speak a line and try to watch the highest rated player for
   two seconds. Return the line length in ticks of a thirtieth of a second, or zero without speech. */
short __fastcall ai_speak_to_player(long ai_index, long line_name);

/* Return the nearest player unit the actor perceives, has just lost, remembers or is reacquiring.
   If none qualifies, compare the players' head markers to the actor's head.
   Return NONE if no player unit is found. */
long __fastcall actor_find_player_to_watch(long actor_index);

/* Returns true if the named flock belongs to the loaded level section and creation succeeds. */
bool __fastcall flock_create_by_name(long name);

/* Returns true if the center of any player unit's bounds is closer to a selected actor
   than the absolute value of distance. A distance exactly equal to the limit does not count. */
bool __fastcall ai_has_player_in_range(long ai_index, real distance);

/* Sends the actor of the current command script to the nearest point of the set in the reference. The
   point in the reference does not matter. */
void __fastcall command_script_move_to_nearest(long point_reference);

/* Move the root of the current actor's attachment hierarchy to a script point and turn it
   toward another point. Both points must be valid. Only flyers tilt. The actor then holds position. */
void __fastcall command_script_teleport_actor(long point_reference, long facing_point_reference);

#endif
