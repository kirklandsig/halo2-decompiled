/* Scripts select actors by squad, squad group, actor or starting location. They can spawn and
   direct units, change what actors perceive and queue orders for individuals or groups.
   Start with s_ai_actor_iterator and s_ai_squad_iterator to see what each selection yields.
   Scenes assign actors to named roles in a shared command script. See s_ai_scene_role
   and joint_command_script_select_role.
   hs_game_evaluators.h declares the other commands of ai_script_commands.cpp, such as
   ai_build_object_list, ai_erase_selection and ai_board_squad_vehicles. */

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

/* s_ai_scene::flags */
enum
{
	k_scene_repeatable_flag = 1, /* The scene can start again after an earlier start. */
	k_scene_allows_vocalizations_flag = 2 /* The scene does not silence vocalizations, the lines actors speak in answer to events. */
};

/* One command script shared by several actors, each in a named role. Only the first trigger counts.
   Without one the scene needs no trigger. ai_scene_try_start (ai_triggers_and_scenes.h) casts and starts it. */
struct s_ai_scene
{
	long name;
	dword flags; /* k_scene_repeatable_flag and k_scene_allows_vocalizations_flag */
	long trigger_count;
	s_ai_scene_trigger *triggers;
	long role_count;
	s_ai_scene_role *roles;
};

CHECK_SIZE(s_ai_scene, 0x18);
CHECK_OFFSET(s_ai_scene, roles, 0x14);

/* The kinds of AI index, the number by which a script names a selection of actors. Its top two bits hold the
   kind. The low word selects the squad, group, actor or starting location. For a location, bits 16 to 29
   select its squad. */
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

/* The kind bits of an actor's index. k_ai_index_none is a script's empty reference: starting location 999 of
   squad 999, which stands for no squad. */
#define k_ai_index_actor_flag 0x80000000
#define k_ai_index_none 0xc3e703e7

/* Which units ai_get_population_statistics counts */
enum
{
	_population_all_units = 0,
	_population_swarm_creatures = 1,
	_population_nonswarm_units = 2
};

/* A walk over the actors of a selection. Actor and starting location references select at most one actor.
   Squad groups include their subgroups. */
struct s_ai_actor_iterator
{
	long squad_index;
	long squad_group_index;
	long actor_index; /* Resolved actor or current squad member. NONE at squad end. */
	bool single_actor; /* cleared after the first attempt to return the resolved actor */
	s_squad_actor_iterator squad_member_iterator;
	s_squad_group_iterator group_iterator;
};

/* A walk over the squads of a selection. Only squad and squad group references yield squads.
   Actor and starting location references yield none. */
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

/* Starts a walk over the selected squads. ai_squad_iterator_next yields them. */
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

/* Returns the next squad, or NULL at the end. squad_index of the iterator holds its index. The iterator is read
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

/* Starts a walk over the selected actors. ai_actor_iterator_next yields them.
   While AI is inactive, only a direct actor reference yields an actor. */
void ai_actor_iterator_new(long ai_index, s_ai_actor_iterator *iterator);

/* Return the next actor and set actor_index, or return NULL at the end. */
s_actor_datum *ai_actor_iterator_next(s_ai_actor_iterator *iterator);

/* Return the actor slot's current handle or the first squad member matching the starting
   location's name. Otherwise return NONE. Supply an occupied slot, since lookup skips
   the occupancy check. Starting locations require active AI. */
long ai_index_resolve_actor(long ai_index);

/* Return the first squad vehicle with the starting location's name, or NONE. */
long ai_find_starting_location_vehicle(long ai_index);

/* Return the unit's actor as a script reference. Without one, return the script's empty reference
   (starting location 999 of squad 999). */
long ai_get_unit_actor_reference(long object_index);

/* Release the listed units' actors. Supply a list of units only. */
void ai_detach_list_actors(long list_index);

/* Set or clear death protection for selected units and swarm creatures.
   Model protection stays in effect. */
void ai_set_death_prevention(long ai_index, bool prevent_death);

/* True if every unit or creature has death protection and body vitality at most 0.0002. An empty selection passes. */
bool ai_is_at_vitality_floor(long ai_index);

/* Change whether AI ignores the listed units or gives them higher priority as targets.
   Both commands skip nonunits. */
void ai_set_units_ignored(long list_index, bool ignore);
void ai_set_target_priority_bonus(long list_index, bool give_bonus);

/* Allow or prevent automatic removal of selected actors. Enabling removal marks their clumps, groups of nearby
   teammates, for review. Cleanup waits until the clump has had no player contact for over ten seconds or has never had
   contact. It spares awake actors less than 15 world units from a player or potentially visible to one.
   Sleeping actors skip both tests. */
void ai_set_cleanup_eligibility(long ai_index, bool allow_cleanup);

/* Change hearing for whole squads while AI is active. Individual selections have no effect. */
void ai_suppress_squad_hearing(long ai_index, bool is_deaf);

/* Set or clear squad or actor blindness. Either flag blocks sight.
   Inactive AI requires a direct actor reference. */
void ai_set_blindness(long ai_index, bool is_blind);

/* Give the object high detection priority for five seconds, even without sight.
   Requires active AI and a squad selection. Only members with an existing object
   reference get the cue. */
void ai_reveal_object_to_squad(long ai_index, long object_index);

/* Enable or disable the behavior that lets each selected actor approach a target
   and adjust its spacing at close range. */
void ai_set_close_approach(long ai_index, bool allow_approach);

/* Return the unit count for population_mode. A single actor needs a unit and counts
   once in any mode, with its unit's body vitality. Squad modes count all units,
   swarm creatures only or units outside swarms, using stored counts.
   squad_update_statistics stores those counts. There an actor with neither unit nor swarm can add
   the previous actor's count again or, if it is the first, the squad index.
   Optional actor count and mean vitality include all actors. A swarm counts once,
   with vitality equal to its current creature count divided by its initial count.
   Squad means are at least zero. An empty selection averages zero. */
long ai_get_population_statistics(long ai_index, short population_mode, long *actor_count, real *average_vitality);

/* Create or renew a team alliance in campaign. Do nothing if either team is NONE.
   A full table of eight alliances permits renewal only.
   Only alliances with the player team can break over incidents. */
void ai_create_team_alliance(short team_a, short team_b);

/* Offer compatible empty seats to the first 64 selected actors whose recorded vehicle
   differs from the outermost vehicle.
   Search its first 64 seats, including those on units attached by its model variant.
   Nearest actors choose first within each group. Actors already boarding choose last.
   Immediate boarding skips the approach and entry animation.
   For loading and exiting, filter_range gives the first scenario filter in the low word
   and the count in the high word. The first filter matching the seat owner's definition
   decides. NONE allows any seat. */
void ai_load_vehicle(long ai_index, long vehicle_index, long filter_range, bool immediate);

/* Ask selected riders in matching seats to leave. NONE matches all seats. */
void ai_exit_vehicles(long ai_index, long filter_range);

/* Set or clear the flag that keeps selected squads awake outside visible clusters in the loaded level section.
   A cluster is a region the game can activate separately. This command requires active AI. */
void ai_squads_set_always_active(long ai_index, bool always_active);

/* Enable or disable aggressive pursuit for selected actors. For a nonswarm actor, a change
   also updates the unit's pursuit flag and clears the record of its previous pursuit action. */
void ai_set_aggressive_pursuit(long ai_index, bool enable);

/* Set or clear unassigned_actor_flag on the unit's actor if it is on the unassigned list.
   Leaving the list clears the flag. Nothing in src/ reads it by name, so its effect is unknown. */
void ai_set_unassigned_actor_flag(long unit_index, bool enabled);

/* Return the low 16 bits of the sum of the selected squads' spawn counts.
   Individual selections return zero. */
short ai_get_spawn_count(long ai_index);

/* Return the vehicle to which the actor's unit is directly attached, or NONE if there is no such vehicle.
   If the actor or starting location resolves, the caller must ensure the actor has a unit.
   Squads, squad groups and unresolved selections return NONE. */
long ai_find_current_transport(long ai_index);

/* Block or reopen the first matching vehicle seat and return true if found.
   Both commands search up to 64 seats on the vehicle and units its model variant
   attaches. Dead units contribute no seats. Only vehicle seats can change. */
bool ai_set_seat_reserved(long vehicle_index, long seat_label, bool block_seat);

/* Block or reopen all seats on every vehicle represented in the seat list.
   Return true unless vehicle_index is NONE, even if the list is empty. */
bool ai_set_all_seats_reserved(long vehicle_index, bool block_seats);

/* Return the highest alert level among the selected actors, or zero if there are none. */
short ai_get_maximum_alertness(long ai_index);

/* Play the sound with sound_scale clamped to [0, 1], on the actor's unit if it has one.
   Return its duration in seconds times wait_scale, or zero on failure. Request a script wait
   that long in rounded game ticks. Swarms cannot start the wait. A negative 16-bit timer
   never expires. Without a script, the signed low 16 bits replace a shorter firing delay. */
real ai_play_sound_and_wait(
	long actor_index, long command_script_instance_index, long label,
	long sound_index, real wait_scale, real sound_scale);

/* Ask one actor's peeking unit to return to the cover pose that matches its peek.
   Return true if the unit accepts. The actor must have a unit. */
bool ai_request_cover_pose(long ai_index);

/* The queue commands take a script definition. Each queue entry is a separate instance. */
/* Append the script to each selected actor's queue if space permits.
   An empty queue makes it active immediately. Its thread runs on a later update if one exists. */
void ai_enqueue_command_script(long ai_index, short script_index);

/* Put the script first in each selected actor's queue if space permits.
   Interrupted orders restart on resumption. */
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

/* Make the actor in the named scene role lead the joint script. Ignore unknown or out-of-range roles.
   If that actor has already left the joint script, its script index is NONE and the joint script ends.
   If the pool was full when the role needed a script, its actor and script indices stay zero. The lookup
   accepts zero, makes that role the leader and clears the follower flag on script slot zero. */
void joint_command_script_select_role(long role_name);

/* Return true if any selected actor has this command script as its active script.
   The script can be active before its thread runs. Supply the script definition
   index, distinct from the index of each copy in g_command_scripts. */
bool ai_is_command_script_running(long ai_index, long script_definition_index);

/* Return true if any selected actor has the script in its queue, including the active script. */
bool ai_has_command_script_queued(long ai_index, long script_definition_index);

/* Count one actor's scripts, including the active one. Return zero for squads, groups or no actor. */
short ai_command_script_count(long ai_index);

/* Approach the object until closer than stop_distance or the target is lost.
   NONE selects the nearest player in range. Distances are in world units.
   Acquire targets closer than acquisition_radius. That radius limits movement goals
   from the starting point until arrival. Then follow_radius limits them from the
   actor's position at first arrival. */
void command_script_approach_object(long object_index, real stop_distance, real acquisition_radius, real follow_radius);

/* Approach the nearest player using the same distances and wait for arrival or loss of the target.
   The actor looks and aims at the player once it finds one in range. */
void command_script_approach_nearest_player(real stop_distance, real acquisition_radius, real follow_radius);

/* Request death for the selected actors' units and swarms, silently if requested.
   Release each actor immediately except the one being updated. */
void __fastcall ai_kill_selected_actors(long ai_index, bool silent);

/* Request spawning for selected squads or one valid starting location, which can
   supply an actor, a vehicle or both. Record the squads or the location's squad
   even if nothing spawns. Actor references and invalid locations leave the record unchanged. */
void __fastcall ai_spawn_selection(long ai_index);

/* Move selected actors and squad vehicles to the destination squad. NONE removes membership.
   Actors unable to activate and those waiting to rejoin a selected squad stay
   unassigned and remember the new destination. */
void __fastcall ai_transfer_to_squad(long ai_index, long squad_index);

/* Request spawning and boarding for selected squads, vehicles first.
   squad_ai_index must name the transport squad. Riders in their own squad's vehicles
   stay aboard. Ask other riders to leave immediately even if no seat is free.
   Only unattached units can board. */
void __fastcall ai_spawn_aboard_transports(long ai_index, long squad_ai_index);

/* Enable active camouflage on the selected actors' units or start fading it out. */
void __fastcall ai_set_active_camouflage(long ai_index, bool enable);

/* Returns the stored combatant count for a squad or group, counting swarm creatures individually. An actor
   or starting location returns 1 if the resolved actor is in combat and 0 otherwise. */
short __fastcall ai_get_combatant_count(long ai_index);

/* Stops the thinking of the actors an AI index names, or starts it again. */
void __fastcall ai_set_actors_braindead(long ai_index, bool stop_thinking);

/* Stops or restarts thinking for actors controlling listed units and their immediate unit children. */
void __fastcall ai_set_list_braindead(long list_index, bool stop_thinking);

/* Give a scenario order to a squad or squad group. Treat any other AI reference as a group.
   Protected orders can prevent a squad or subgroup from inheriting the order. */
void __fastcall ai_assign_orders(long ai_index, short order_index);

/* Create an actor for the unit using the squad's character and add it to the squad.
   This requires active AI, a unit and a squad character. Taking control releases the
   previous actor even if placement then fails. */
void __fastcall ai_attach_unit_to_squad(long unit_index, long squad_index);

/* Attach each listed unit to the squad as in ai_attach_unit_to_squad.
   The list must contain only units. */
void __fastcall ai_attach_list_to_squad(long list_index, long squad_index);

/* Set the team of the selected squads and, while AI is active, their actors and units
   or swarm creatures. Skip individual selections and a team of NONE.
   A swarm walk stops at the first creature without AI data. */
void __fastcall ai_set_squad_team(long ai_index, short team);

/* Return true if the named trigger holds for the selected squad or group.
   A latched trigger stays true for all squads and groups.
   Unknown names and other selections give false. */
bool __fastcall ai_named_trigger_is_true(char const *name, long ai_index);

/* Restore the units' health and shields. Top up the current grenade type to a random
   count within the character's limits, inclusive, if defined. Adding grenades also
   selects that type next. */
void __fastcall ai_restore_vitality_and_grenades(long ai_index);

/* Try to play the line for the first selected actor. Return its duration rounded to
   the nearest thirtieth of a second, in ticks, or zero if no line plays. */
short __fastcall ai_play_vocalization(long ai_index, long line_name);

/* Try to play the line for the first selected actor. Return its length in ticks of a
   thirtieth of a second, rounded to the nearest tick, or zero without speech.
   Unless the line is NONE, try to watch the highest rated known player for two seconds
   even if playback fails. */
short __fastcall ai_speak_to_player(long ai_index, long line_name);

/* Return the nearest player unit by recorded distance among those the actor perceives,
   has just lost, remembers or is reacquiring. Otherwise compare head positions.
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

/* Move the root of the current actor's attachment hierarchy to one script point and turn it toward
   another. Both points must be valid. Only flyers tilt. If the points give no usable direction,
   try the unit's current facing. Nonflyers use its horizontal component or the default forward
   direction if that component is unusable. Then ask the actor to hold position. */
void __fastcall command_script_teleport_actor(long point_reference, long facing_point_reference);

#endif
