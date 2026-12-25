/* The squads of the ai and the groups they form: creating them from the scenario, spawning their actors
   and vehicles, the lists of their members, waking and suspending them, their statistics, and the
   orders and areas they follow. */

#ifndef SQUAD_MANAGEMENT_H
#define SQUAD_MANAGEMENT_H

#include "base_definitions.h"

struct s_squad_iterator;
struct s_squad_definition_entry;
struct s_squad_definition_view;

/* Empties both pools, creates the squads and groups that the scenario defines and links them into their
   hierarchy. */
void __fastcall squad_load_scenario_definitions(void);

/* Allocates the pools of the squads and squad groups and puts every behavior type in the default set. */
void __fastcall squad_storage_initialize(void);

/* For a biped that has not moved during its burst at a prop, count impacts at least 0.5 units short of the
   firing distance (+0x71c) unless the hit object shares the target's root. */
void __fastcall actor_on_projectile_impact(long object_index, long target_index);

/* Blends the actor's unit into one of the 13 animation channels for dialogue over half a second. value is
   the time in ticks that the animation goes on for. */
void __fastcall actor_blend_dialogue_animation(long actor_index, short channel, short value);

/* Searches the order's areas or, without an order, the squad's scenario areas. */
void __fastcall squad_begin_area_search(s_squad_iterator *iterator, short squad_index, short flags, short mode);

/* Takes a vehicle out of the list of its squad. */
void __fastcall squad_unlink_vehicle_member(long squad_index, long object_index);

/* Checks whether any member can be active in the loaded structure bsp. An unassigned actor that waits to
   join the squad again counts as a member. */
bool __fastcall squad_can_activate(long squad_index);

/* Fire is obstructed after more than a second of blockage or when the count adjusted by
   actor_on_projectile_impact exceeds six. */
long __fastcall actor_has_obstructed_fire(long actor_index);

/* Returns the next area of a search, or NONE at the end; palette_index of the iterator names the list it
   is in. A squad with a target (+0x80) uses only the areas that squad_select_target_areas has chosen
   around it. */
short __fastcall squad_find_next_area(s_squad_iterator *iterator);

/* Checks whether every actor of the squad has reached its firing position. This also holds for an empty
   squad. */
bool __fastcall squad_is_in_position(long squad_index);

/* Checks whether every actor of the squad is in a vehicle. This also holds for an empty squad. */
bool __fastcall squad_is_fully_mounted(long squad_index);

/* Returns the squad's order in the scenario, or NULL without one. */
s_squad_definition_entry *__fastcall squad_get_order_definition(s_squad_definition_view const *squad);

/* Takes the actor out of its squad and marks the squad for new statistics. keep_count leaves the squad's
   count of actors as it is. */
void __fastcall squad_remove_actor(long actor_index, bool keep_count);

/* Puts the actor on the unassigned list, notes the time and gives up its firing positions. */
void __fastcall actor_add_to_unassigned_list(long actor_index);

/* Takes the actor off the unassigned list. */
void __fastcall actor_remove_from_unassigned_list(long actor_index);

bool __fastcall squad_is_in_group(long squad_index, long group_index);
void __stdcall squad_on_object_deleted(long group_index);

/* Moves a vehicle from the list of its squad to that of another, or of none for NONE. An index without its
   high word gets it from the squad's record. */
void __fastcall squad_assign_vehicle(long squad_index, long object_index);

/* Each balance tracks actual substitutions minus expected substitutions. */
bool __fastcall squad_roll_character_substitution(short squad_index, real probability);

/* Puts the squad and its active actors to sleep. Each actor notes the time, and the count of active actors
   goes down. */
void __fastcall squad_suspend_members(long squad_index);

/* If enabled is set, value gives the chance for mode 1, 2 or the default (0). */
void __fastcall squad_get_character_substitution_chance(
	long definition_index, short mode, bool *enabled, bool *forced, real *value);

/* Returns the distance from the actor to the edge of the nearest area of the squad, 0 inside one. mode is
   that of squad_begin_area_search. */
real __fastcall squad_get_nearest_area_distance(long squad_index, long actor_index, short mode);

/* Loads the vehicles and actors of other_squad_index into the vehicles of squad_index, as far as these
   have free seats. */
void __fastcall squad_board_transport_vehicles(long squad_index, long other_squad_index);

/* Recounts units and combatants and averages health by actor. */
void __fastcall squad_update_statistics(long squad_index);

/* An actor that can activate binds the squad to the loaded structure BSP. */
void __fastcall squad_add_actor(long actor_index, short squad_index, bool keep_team);

/* Each call advances squad timers by one second. */
void __fastcall squad_update_activation(void);

/* Updates the statistics of the squads whose actors have changed (flag 0x100). */
void __fastcall squad_update_pending_statistics(void);

/* Counts down the wait (+0x2c) of an actor that is looking for a squad (+0x3c) and then moves it to one
   nearby. If there is none it tries again in three seconds. */
void __fastcall actor_update_squad_reassignment(long actor_index);

/* Sets a direct order (is_own_order, flag 0x40) or an inherited one. */
void __stdcall squad_set_orders(long squad_index, short order_index, long is_own_order);

/* Spawns the squads that are there from the start of the map (flag 0x1000 of the definition). */
void __fastcall squad_spawn_on_map_start(void);

/* Initializes parents before applying the group's scenario order. */
void __stdcall squad_group_initialize_orders(long group_index, dword *handled_groups);

/* Passes the order down to initialized groups and squads as an inherited order. A group whose own order
   has flag 1 blocks an inherited change for its entire subtree. A squad keeps any order with flag 1,
   even an inherited one. */
void __stdcall squad_group_propagate_orders(long group_index, short order_index, long is_own_order);

/* Updates the squads each tick. */
void __fastcall squad_update_all(void);

/* Spawns a squad using the difficulty count for actor_count NONE. */
void __fastcall squad_spawn(
	short actor_count, long squad_index, short location_index, bool from_vehicle, bool collect_garbage);

#endif
