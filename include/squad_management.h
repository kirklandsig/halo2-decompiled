/* AI squads share orders, search areas, vehicles and a team. A group passes orders down to its
   squads and collects statistics from them. Visibility helps decide which members stay awake.
   Three functions deal with single actors. actor_on_projectile_impact and actor_has_obstructed_fire
   detect blocked fire. actor_blend_dialogue_animation blends a gesture into the animation of
   a speaker or listener. The last two declarations cover the regular AI tick (squad_update_all)
   and spawning members and vehicles (squad_spawn). */

#ifndef SQUAD_MANAGEMENT_H
#define SQUAD_MANAGEMENT_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The types of areas in an order (s_order_area_selection), and the flags that ask squad_begin_area_search for them. */
enum
{
	_area_type_default = 0,
	_area_type_search = 1,
	_area_type_preferred = 2,
	k_area_type_default_flag = 1 << _area_type_default,
	k_area_type_search_flag = 1 << _area_type_search,
	k_area_type_preferred_flag = 1 << _area_type_preferred
};

struct s_scenario_order;
struct s_squad_order_view;

/* A search through the areas of a squad. squad_begin_area_search starts it, and each call of
   squad_find_next_area puts the area it returns into current and the area's zone into zone_index. Use the
   unsigned zone index for the scenario lookup and the signed one when saving the choice. */
struct s_squad_area_search
{
	short squad_index; /* The squad that supplies the areas. */
	short current;
	short next; /* Next slot to examine. Test the return value of squad_find_next_area for the end.
	               An empty order list can leave next at zero. */
	union
	{
		short zone_index;
		word unsigned_zone_index;
	};
	short flags; /* Requested area types, one bit each. */
	bool uses_vehicle_areas;
	bool unknown0b; /* Area searches clear this flag and never read it. */
	bool ignores_vehicle_filter;
	byte unknown0d[3];
	s_scenario_order *order; /* NULL if the squad has no order. Without a target or an order,
	                           the search uses the starting zone. */
};
CHECK_OFFSET(s_squad_area_search, current, 2);
CHECK_OFFSET(s_squad_area_search, zone_index, 6);
CHECK_OFFSET(s_squad_area_search, order, 0x10);
CHECK_SIZE(s_squad_area_search, 0x14);

/* Empties both pools, creates the squads and groups that the scenario defines and links them into their
   hierarchy. */
void __fastcall squad_load_scenario_definitions(void);

/* Allocates the pools of the squads and squad groups and puts every behavior type in the default set. */
void __fastcall squad_storage_initialize(void);

/* Counts the shots of an actor that hit something short of their target, for actor_has_obstructed_fire.
   A shot counts if it comes from a biped's current stationary burst at a prop, an object the actor knows
   about, and hits at least 0.5 units short. Hits closer to the intended distance or on any object
   that shares the target's root reduce the count by two, down to zero.
   The root is the topmost object in a chain of attachments.
   Shots that fall under gravity change nothing. */
void __fastcall actor_on_projectile_impact(long projectile_index, long hit_object_index);

/* Blend the actor's unit into dialogue animation channel 0 through 12 over half a second and set the
   actor's dialogue timer to duration_ticks. Ignore other channels. */
void __fastcall actor_blend_dialogue_animation(long actor_index, short channel, short duration_ticks);

/* Starts a search through the areas where the squad may fight. squad_find_next_area then gives them one by one.
   An order can borrow the areas of another squad, which then supplies them. Bit n of flags requests order
   area type n. Type 2 falls back to type 0 if absent. Without an order, search the starting zone.
   Mode 1 selects vehicle areas, 2 accepts both and other values select foot areas.
   A squad_index of NONE starts an empty walk. */
void __fastcall squad_begin_area_search(
	s_squad_area_search *iterator, short squad_index, short flags, short mode);

/* Take the vehicle out of the squad's list and clear its squad index, if it is in that list. */
void __fastcall squad_unlink_vehicle_member(long squad_index, long object_index);

/* Checks whether any member can be active in the loaded structure BSP, the part of the level that is in
   memory. An unassigned actor that waits to join the squad again counts as a member. */
bool __fastcall squad_can_activate(long squad_index);

/* Return whether something keeps blocking the actor's fire: for more than a second, or for more than six
   shots by the count of actor_on_projectile_impact. */
long __fastcall actor_has_obstructed_fire(long actor_index);

/* Return the index of the next area within its zone and set zone_index to the zone, or return NONE at the end.
   A squad with a target uses the areas selected around it and ignores the area types of the order. The
   vehicle filter still applies. Even a zero target area count lets the walk examine the first slot. */
short __fastcall squad_find_next_area(s_squad_area_search *iterator);

/* Checks whether every actor of the squad has reached its firing position. This also holds for an empty
   squad. */
bool __fastcall squad_is_in_position(long squad_index);

/* Checks whether every actor of the squad is in a vehicle or is itself a vehicle. This also holds for an
   empty squad. */
bool __fastcall squad_is_fully_mounted(long squad_index);

/* Returns the squad's order in the scenario, or NULL without one. squad is an s_squad_datum, seen through a view
   of its start to match the original's code. */
s_scenario_order *__fastcall squad_get_order_definition(s_squad_order_view const *squad);

/* The functions that add an actor to a squad or to the unassigned list or take it out do nothing while the
   AI is inactive. */

/* Takes the actor out of its squad and marks the squad for new statistics. keep_count leaves the squad's
   count of actors as it is. */
void __fastcall squad_remove_actor(long actor_index, bool keep_count);

/* Puts the actor on the unassigned list, notes the time and gives up its firing positions. */
void __fastcall actor_add_to_unassigned_list(long actor_index);

/* Takes the actor off the unassigned list, on which it must be, and clears its flag for scripts. */
void __fastcall actor_remove_from_unassigned_list(long actor_index);

/* Return true if group_index is the direct parent or any ancestor of the squad. */
bool __fastcall squad_is_in_group(long squad_index, long group_index);

/* Clear the target of every squad tracking the deleted object. */
void __stdcall squad_on_object_deleted(long object_index);

/* Move the vehicle to the new squad or unlink it for NONE. The salt in the high word of a squad
   index distinguishes successive occupants of the same pool slot. If the index lacks the salt,
   take it from the squad's record. */
void __fastcall squad_assign_vehicle(long squad_index, long object_index);

/* Return whether to substitute the character. Adjust the chance by the larger absolute imbalance
   between actual and expected substitutions, using the squad balance and one third of the global balance.
   Update both balances after the roll. */
bool __fastcall squad_roll_character_substitution(short squad_index, real probability);

/* Puts the squad and its active actors to sleep. Each actor put to sleep records the time and
   reduces the count of active actors by one. */
void __fastcall squad_suspend_members(long squad_index);

/* Sets enabled to tell the caller whether to roll for a substitute character.
   If enabled is true, pass probability to squad_roll_character_substitution and ignore forced.
   Otherwise use forced and ignore probability. The unused output may be left unchanged.
   mode is the squad's substitution_mode. Modes 1 and 2 take the chance for the difficulty from tables of their
   own, 3 disables substitution, 4 forces it if the chance of mode 2 is positive and otherwise gives a
   probability of zero. Any other mode takes the default table. The first tables found on the character
   or its parents supply the chances. Without tables there is no substitute. The campaign modifier
   overrides all this and forces substitution. */
void __fastcall squad_get_character_substitution_chance(
	long character_tag_index, short mode, bool *enabled, bool *forced, real *probability);

/* Return the distance from the actor to the edge of the squad's nearest area, zero inside one.
   Return the largest real if the squad is not bound to the loaded BSP, the actor's team is hostile
   to the squad's team or the squad has no eligible area. Mode is the same as for squad_begin_area_search. */
real __fastcall squad_get_nearest_area_distance(long squad_index, long actor_index, short mode);

/* Try to load the other squad's vehicles first, then its actors, into compatible seats of this
   squad's transports. Riders in their own squad's vehicles stay there. Ask riders in other
   vehicles to leave immediately, even if no transport seat is available.
   Do nothing if either index is NONE. */
void __fastcall squad_board_transport_vehicles(long squad_index, long other_squad_index);

/* Recount units and combatants and average vitality by actor. Only members tracking a prop contribute
   to peak alertness and set the combat flag at alertness 7 or higher. Only orders that target
   a player or borrow another squad's areas request a new selection of target areas here.
   They do so if no selection time is recorded or more than two seconds have passed.
   Without a target, the request updates the time but leaves the area list alone. */
void __fastcall squad_update_statistics(long squad_index);

/* Add the actor to the squad and give it the squad's team unless keep_team is set.
   Do nothing while the AI is inactive. A member that can activate binds the squad to the loaded BSP.
   A changed binding sends previous members to the unassigned list. */
void __fastcall squad_add_actor(long actor_index, short squad_index, bool keep_team);

/* Wake or suspend squads and unassigned actors. Each call counts as one second for the squad's
   activation timers. The regular update runs once a second. Squad initialization also calls this function.
   A squad has a five-second grace period after its last reason to stay awake.
   Unassigned actors wake in visible clusters, the rooms of the level that a player can see.
   An awake actor following a valid path can stay awake if the point just above its destination
   is in a visible cluster. This lasts for less than 15 seconds after the actor becomes
   unassigned or is last in a visible cluster. */
void __fastcall squad_update_activation(void);

/* Updates the statistics of the squads whose actors have changed. */
void __fastcall squad_update_pending_statistics(void);

/* Counts down the actor's wait and then searches for a nearby squad.
   The actor stops looking even if its current squad wins. If another squad wins, the actor
   joins it or waits on the unassigned list until it can activate. If no squad qualifies,
   the actor tries again in three seconds. */
void __fastcall actor_update_squad_reassignment(long actor_index);

/* Give the squad an order of its own or one inherited from its group, or clear it with NONE.
   Pass 1 for the squad's own order and 0 for an inherited order. Only the low byte of is_own_order
   is read. Even a repeated order restarts the timer, cancels delayed changes and restores the primary
   area list. Only changes of order or ownership update members, scripts and behavior styles. */
void __stdcall squad_set_orders(long squad_index, short order_index, long is_own_order);

/* Spawns the squads that are there from the start of the map. */
void __fastcall squad_spawn_on_map_start(void);

/* Set up a group's first order. Pass the group slot without its salt. For the first call,
   clear handled_groups and provide one bit per group. Recursive calls share this array.
   Skip initialized or marked groups. Mark completed groups in handled_groups.
   Mark the group initialized before visiting its parent so the parent can pass an order
   down to it. The group's own valid scenario order then takes precedence. Without one,
   the group takes the parent's order at this last step only if the group already has an order. */
void __stdcall squad_group_initialize_orders(long group_index, dword *handled_groups);

/* Set the group's order and pass it down to initialized groups and squads as inherited. A group's own
   protected order blocks an inherited change to its subtree. Individual squads keep even inherited
   protected orders. */
void __stdcall squad_group_propagate_orders(long group_index, short order_index, long is_own_order);

/* Updates the squads each AI tick. ai_run_tick calls this while the AI is active and enabled,
   except on a distributed client. Changed squads get new statistics at once. Active squads get
   them every half second, spread over the ticks. Activity is checked once a second, group totals
   and orders every two seconds at tick offset 10. */
void __fastcall squad_update_all(void);

/* Spawn squad members and the vehicles specified by their starting locations.
   Do nothing while the AI is inactive. Attempt actor_count spawns, or use the difficulty for NONE.
   A specific location allows at most one attempt. Once a placed vehicle accepts a spawn request,
   this call skips all remaining direct spawns and squad initialization. The vehicle calls back
   with from_vehicle set only when a positive spawn countdown reaches zero and the vehicle
   is still intact. If the spawn animation fails to start, the request ends without a callback.
   collect_garbage requests cleanup before each actor is created. */
void __fastcall squad_spawn(
	short actor_count, long squad_index, short location_index, bool from_vehicle, bool collect_garbage);

#endif
