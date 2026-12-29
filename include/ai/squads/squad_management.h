/* Manages the AI's squads and groups of squads. It creates both and gives them orders. It spawns, wakes and suspends
   squads. Start with squad_update_all and squad_spawn, the last two functions. The top of squad_management.cpp explains
   the words used here. Two functions decide whether another character spawns in place of the squad's own
   (squad_get_character_substitution_chance and squad_roll_character_substitution). AI squads share orders, search
   areas, vehicles and a team. Groups pass orders down and collect statistics. Visibility helps decide which members
   stay awake. Individual actors check for blocked fire and request dialogue gestures. */

#ifndef SQUAD_MANAGEMENT_H
#define SQUAD_MANAGEMENT_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The types of areas in an order (s_order_area_selection), and the flags that ask squad_begin_area_search for them.
   When an actor searches an order's area list, the type filter always includes preferred areas.
   Their positions give an actor on foot a bonus.
   Search areas count while s_actor_view::uses_search_areas is set, as during a search. Default areas can be left out,
   but not if the list has no preferred area. */
enum
{
	_area_type_default = 0,
	_area_type_search = 1,
	_area_type_preferred = 2,
	k_area_type_default_flag = 1 << _area_type_default,
	k_area_type_search_flag = 1 << _area_type_search,
	k_area_type_preferred_flag = 1 << _area_type_preferred
};

/* The mode of squad_begin_area_search: whom the areas are for. */
enum
{
	k_foot_areas = 0,
	k_vehicle_areas = 1,
	k_foot_and_vehicle_areas = 2
};

struct s_scenario_order;
struct s_squad_order_view;

/* squad_begin_area_search starts the search. squad_find_next_area stores its result in current
   and sets zone_index only on success. Use the unsigned zone index for scenario lookups
   and the signed one to save the choice. */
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
	bool unused_search_flag; /* A search with a valid squad clears this flag and never reads it. */
	bool ignores_vehicle_filter;
	byte unknown0d[3];
	s_scenario_order *order; /* Without an order (NULL) or a target, the search uses the supplying squad's starting zone. */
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

/* Counts shots that fall short during a biped's stationary burst at a prop, an object the actor knows about.
   Ignore shots with aims_with_gravity set, shots older than the burst and bursts starting before tick one.
   Add one if travel before the impact step falls at least 0.5 units short of aim distance, unless the hit and target share the topmost attached object. Otherwise subtract two, down to zero. */
void __fastcall actor_on_projectile_impact(long projectile_index, long hit_object_index);

/* Request a half-second blend into dialogue channel 0 through 12 and set the timer
   to duration_ticks even without an animation. Ignore other channels. */
void __fastcall actor_blend_dialogue_animation(long actor_index, short channel, short duration_ticks);

/* Starts a search for fighting areas, following orders that borrow another squad's areas.
   Without an order, the supplying squad needs a nonempty starting zone even with a target.
   Bit n requests order area type n. Preferred areas fall back to default if the unfiltered
   active list has none. mode is k_vehicle_areas, k_foot_and_vehicle_areas for both kinds or, with any
   other value, areas for troops on foot. A squad_index of NONE sets only next to NONE for an empty search. */
void __fastcall squad_begin_area_search(
	s_squad_area_search *iterator, short squad_index, short flags, short mode);

/* Take the vehicle out of the squad's list and clear its squad index, if it is in that list. */
void __fastcall squad_unlink_vehicle_member(long squad_index, long object_index);

/* Returns true if a member or an unassigned actor waiting to join can activate in the loaded BSP,
   the part of the level in memory. Pass the squad's pool slot without the high word of its index.
   When the AI is inactive, only unassigned actors count. */
bool __fastcall squad_can_activate(long squad_index);

/* Return true if blocked firing-line checks exceed one second's worth of ticks or the count
   kept by actor_on_projectile_impact exceeds six. A clear firing-line check resets the tick count. */
long __fastcall actor_has_obstructed_fire(long actor_index);

/* Return the next area's index within its zone and set zone_index, or return NONE at the end.
   Target areas take precedence and obey only the vehicle filter. An open search checks
   the first target slot even for a zero count. A negative count skips the list. */
short __fastcall squad_find_next_area(s_squad_area_search *iterator);

/* Returns true if every actor in the squad has reached its firing position.
   NONE checks the unassigned actors. An empty list or inactive AI gives true. */
bool __fastcall squad_is_in_position(long squad_index);

/* Returns true if every actor in the squad rides a vehicle or is itself a vehicle.
   NONE checks the unassigned actors. An empty list or inactive AI gives true. */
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

/* Return true if the group slot, passed without its salt, names an ancestor of the squad. */
bool __fastcall squad_is_in_group(long squad_index, long group_index);

/* While the AI is active, clear the target of every squad tracking the deleted object. */
void __stdcall squad_on_object_deleted(long object_index);

/* Move the vehicle to the new squad or unlink it for NONE. The salt in the high word of a squad
   index distinguishes successive occupants of the same pool slot. If the index lacks the salt,
   take it from the squad's record. */
void __fastcall squad_assign_vehicle(long squad_index, long object_index);

/* Return true if the roll selects a substitute character. Subtract the larger in magnitude
   of the squad balance and one third of the global balance, favoring the squad on ties.
   Both balances accumulate the result (0 or 1) minus the original probability. */
bool __fastcall squad_roll_character_substitution(short squad_index, real probability);

/* Clears the squad's active flag and, while the AI is active, puts its awake actors to sleep.
   Each actor put to sleep records the time and reduces the count of awake actors by one. */
void __fastcall squad_suspend_members(long squad_index);

/* Finds the chance that a substitute spawns in place of the given character.
   If enabled is true, pass probability to squad_roll_character_substitution. Otherwise forced tells whether the
   substitute spawns. The unused output
   may stay unchanged. Pass the squad's substitution_mode. Modes 1 and 2 use separate difficulty tables, 3 disables
   substitution and 4 selects a substitute if the mode 2 chance is positive or requests a roll at zero otherwise. Other
   modes use the default table. Use Normal outside campaign and the first tables on the character or its parents.
   Without tables only the campaign modifier selects a substitute. The modifier overrides all modes. */
void __fastcall squad_get_character_substitution_chance(
	long character_tag_index, short mode, bool *enabled, bool *forced, real *probability);

/* Return the distance from the actor to the edge of the squad's nearest area, zero inside one.
   Return the largest real if the squad is not bound to the loaded BSP, the actor's team is hostile
   to the squad's team or the squad has no eligible area. Mode is the same as for squad_begin_area_search. */
real __fastcall squad_get_nearest_area_distance(long squad_index, long actor_index, short mode);

/* Try to load the other squad's vehicles, then its unattached actors, into compatible seats on this squad's
   transports or their children. Ask riders to exit immediately if their mount's controlling parent is a vehicle outside
   their squad, even without a free seat. Do nothing if either index is NONE. */
void __fastcall squad_board_transport_vehicles(long squad_index, long other_squad_index);

/* Recount units and combatants and average vitality by stored actor count. A swarm counts
   as one actor but one unit per creature. Multiply the sum of actor positions by unit count.
   Only actors tracking a prop contribute to peak alertness and signal combat at level 7 or up.
   Orders targeting players or borrowing areas request target areas initially and after more
   than two seconds. Player orders select the last qualifying player's unit or NONE.
   Without a target, only the selection time changes in the area list update. */
void __fastcall squad_update_statistics(long squad_index);

/* Add the actor to the squad and give it the squad's team unless keep_team is set.
   Do nothing while the AI is inactive. A member that can activate binds the squad to the loaded BSP.
   A changed binding sends previous members to the unassigned list. */
void __fastcall squad_add_actor(long actor_index, short squad_index, bool keep_team);

/* Wake or suspend squads and unassigned actors. The regular check runs once a second. Squad initialization also
   calls this function. Each call advances squad timers by one second. A reason to stay awake gives a squad five
   seconds of grace. For the first 20 seconds of inactivity, an ordered squad can also wake if
   its areas overlap visible clusters, regions of the level a player can see. Eligible unassigned actors wake in visible
   clusters. An awake actor following a valid path can stay awake if the point just above its destination is visible.
   This lasts for under 15 seconds after unassignment or its last visible position. */
void __fastcall squad_update_activation(void);

/* While the AI is active, updates statistics for squads marked when actors join or leave. */
void __fastcall squad_update_pending_statistics(void);

/* Looks for a new squad for an actor that waits for one (awaiting_squad_flag).
   Counts down one tick per call before searching for a nearby squad. Any winner ends
   the search, even the current squad. The actor joins a new squad or waits unassigned
   until it can activate. With no winner, it sets a retry delay of three seconds' worth of updates.
   Dynamic firing points can extend the delay or clear it. */
void __fastcall actor_update_squad_reassignment(long actor_index);

/* Give the squad an order of its own or one inherited from its group, or clear it with NONE.
   Pass 1 for the squad's own order and 0 for an inherited order. Only the low byte of is_own_order
   is read. Even a repeated order restarts the timer, cancels delayed changes and restores the primary
   area list. Only changes of order or ownership update members, scripts and behavior styles. */
void __stdcall squad_set_orders(long squad_index, short order_index, long is_own_order);

/* While the AI is active, requests spawns for squads marked to start on the map. */
void __fastcall squad_spawn_on_map_start(void);

/* Set up a group's first order. Pass an unsalted group slot and a shared handled_groups
   array, initially clear, with one bit per group. Skip initialized or marked groups.
   Initialize before visiting the parent so its order can pass down. Then apply the group's
   valid scenario order or try inheritance only if both group and initialized parent have
   orders. The group's own protected order blocks inheritance. Mark the group on completion. */
void __stdcall squad_group_initialize_orders(long group_index, dword *handled_groups);

/* Set the group's order and pass it down to initialized groups and squads as inherited. A group's own
   protected order blocks an inherited change to its subtree. Individual squads keep even inherited
   protected orders. */
void __stdcall squad_group_propagate_orders(long group_index, short order_index, long is_own_order);

/* Updates the squads for one tick. ai_run_tick calls this while the AI is active and enabled, except on a
   distributed client. The activity check runs once a second. Recount marked squads before it and at the end of each tick.
   Stagger active squad recounts over half a second. Update group totals and orders every two seconds at tick offset 10. */
void __fastcall squad_update_all(void);

/* Spawn squad members and vehicles while the AI is active. Attempt actor_count spawns
   or, for NONE, the scenario's count for the difficulty (Normal outside campaign). A specific location overrides
   the count and allows at most one attempt. collect_garbage requests cleanup before each actor creation.
   Once a placed vehicle accepts a request, skip further direct spawns and initialization
   but allow more vehicle requests. Otherwise initialize and update activity even on failure.
   An intact vehicle calls back with from_vehicle set only when a positive countdown expires.
   A failed animation start prevents the callback. The callback skips availability checks,
   vehicle requests and garbage collection. */
void __fastcall squad_spawn(
	short actor_count, long squad_index, short location_index, bool from_vehicle, bool collect_garbage);

#endif
