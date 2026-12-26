/* AI squads share orders, search areas, vehicles and a team. A group passes orders down to its
   squads and collects statistics from them. Visibility helps decide which members stay awake. */

#ifndef SQUAD_MANAGEMENT_H
#define SQUAD_MANAGEMENT_H

#include "base_definitions.h"
#include "layout_checks.h"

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

/* squad_find_next_area updates both indices before returning the area. Use the unsigned
   zone index for the scenario lookup and the signed one when saving the choice. */
struct s_squad_iterator
{
	short squad_index;
	short current;
	short next; /* NONE at the end. */
	union
	{
		short zone_index;
		word unsigned_zone_index;
	};
	short flags;
	bool uses_vehicle_areas;
	bool unknown0b; /* Area searches clear this flag and never read it. */
	bool ignores_vehicle_filter;
	byte unknown0d[3];
	s_scenario_order *definition;
};
CHECK_OFFSET(s_squad_iterator, current, 2);
CHECK_OFFSET(s_squad_iterator, zone_index, 6);
CHECK_OFFSET(s_squad_iterator, definition, 0x10);
CHECK_SIZE(s_squad_iterator, 0x14);

/* Empties both pools, creates the squads and groups that the scenario defines and links them into their
   hierarchy. */
void __fastcall squad_load_scenario_definitions(void);

/* Allocates the pools of the squads and squad groups and puts every behavior type in the default set. */
void __fastcall squad_storage_initialize(void);

/* For a projectile from a biped's current stationary burst at a prop, count hits at least 0.5 units short.
   Hits closer to the intended distance or on the target's root reduce the count by two, down to zero. */
void __fastcall actor_on_projectile_impact(long projectile_index, long hit_object_index);

/* Blend the unit into channel 0 through 12 over half a second and set its dialogue timer to duration_ticks.
   Ignore other channels. */
void __fastcall actor_blend_dialogue_animation(long actor_index, short channel, short duration_ticks);

/* Follow borrowed areas to the supplying squad. Bit n of flags requests order area type n.
   Type 2 falls back to type 0 if absent. Without orders, search the starting zone.
   Mode 1 selects vehicle areas, 2 accepts both and other values select foot areas.
   A squad_index of NONE starts an empty walk. */
void __fastcall squad_begin_area_search(s_squad_iterator *iterator, short squad_index, short flags, short mode);

/* Unlink the vehicle and clear its squad index if it belongs to this list. */
void __fastcall squad_unlink_vehicle_member(long squad_index, long object_index);

/* Checks whether any member can be active in the loaded structure BSP. An unassigned actor that waits to
   join the squad again counts as a member. */
bool __fastcall squad_can_activate(long squad_index);

/* Fire is obstructed after more than a second of blockage or when the count adjusted by
   actor_on_projectile_impact exceeds six. */
long __fastcall actor_has_obstructed_fire(long actor_index);

/* Return the next area index and set zone_index to its zone, or return NONE at the end.
   With a target, use its selected areas and ignore the order type mask. The vehicle filter
   still applies. Even a zero target area count lets the walk examine the first slot. */
short __fastcall squad_find_next_area(s_squad_iterator *iterator);

/* Checks whether every actor of the squad has reached its firing position. This also holds for an empty
   squad. */
bool __fastcall squad_is_in_position(long squad_index);

/* Checks whether every actor of the squad is in a vehicle. This also holds for an empty squad. */
bool __fastcall squad_is_fully_mounted(long squad_index);

/* Returns the squad's order in the scenario, or NULL without one. */
s_scenario_order *__fastcall squad_get_order_definition(s_squad_order_view const *squad);

/* Actor membership changes and unassigned list operations do nothing while AI is inactive. */

/* Takes the actor out of its squad and marks the squad for new statistics. keep_count leaves the squad's
   count of actors as it is. */
void __fastcall squad_remove_actor(long actor_index, bool keep_count);

/* Puts the actor on the unassigned list, notes the time and gives up its firing positions. */
void __fastcall actor_add_to_unassigned_list(long actor_index);

/* Unlink a listed actor and clear the script flag for unassigned actors. */
void __fastcall actor_remove_from_unassigned_list(long actor_index);

/* Return true if group_index is the direct parent or any ancestor of the squad. */
bool __fastcall squad_is_in_group(long squad_index, long group_index);

/* Clear the target of every squad tracking the deleted object. */
void __stdcall squad_on_object_deleted(long object_index);

/* Move the vehicle to the new squad or unlink it for NONE. If the squad index lacks its high word,
   take the identifier from the squad record. */
void __fastcall squad_assign_vehicle(long squad_index, long object_index);

/* Return whether to substitute the character. Adjust the chance by the larger absolute imbalance
   between actual and expected substitutions, using the squad balance and one third of the global balance.
   Update both balances after the roll. */
bool __fastcall squad_roll_character_substitution(short squad_index, real probability);

/* Puts the squad and its active actors to sleep. Each actor notes the time, and the count of active actors
   goes down. */
void __fastcall squad_suspend_members(long squad_index);

/* For this character and difficulty, modes 1 and 2 select separate chance tables, 3 disables substitution
   and 4 forces it for a positive mode 2 chance or selects a zero probability otherwise.
   Use probability only if enabled, otherwise use forced. The campaign modifier overrides either result. */
void __fastcall squad_get_character_substitution_chance(
	long definition_index, short mode, bool *enabled, bool *forced, real *probability);

/* Return the distance to the nearest area edge, zero inside or the largest real for another BSP,
   a hostile squad or no eligible areas. Mode is the same as for squad_begin_area_search. */
real __fastcall squad_get_nearest_area_distance(long squad_index, long actor_index, short mode);

/* Load the other squad's vehicles first, then its actors, into compatible seats of this squad's
   transports. Do nothing if either index is NONE. */
void __fastcall squad_board_transport_vehicles(long squad_index, long other_squad_index);

/* Recount units and combatants and average vitality by actor. Only members tracking a prop contribute
   to peak alertness and set the combat flag at alertness 7 or higher. Only orders that target
   a player or borrow another squad's areas refresh target areas here, on the first update
   or after more than two seconds. */
void __fastcall squad_update_statistics(long squad_index);

/* When AI is active, link the actor and adopt the squad team unless keep_team is set. A member that can
   activate binds the squad to the loaded BSP. A changed binding sends previous members to the unassigned list. */
void __fastcall squad_add_actor(long actor_index, short squad_index, bool keep_team);

/* Advance squad timers by one second. A wake condition resets a five-second grace period.
   Check unassigned actors separately against visible clusters and their destinations. */
void __fastcall squad_update_activation(void);

/* Updates the statistics of the squads whose actors have changed. */
void __fastcall squad_update_pending_statistics(void);

/* Counts down the wait of an actor that is looking for a squad and then moves it to one
   nearby. If there is none it tries again in three seconds. */
void __fastcall actor_update_squad_reassignment(long actor_index);

/* Set a direct or inherited order, or clear it with NONE. Even a repeated order restarts the timer,
   cancels delayed changes and restores the primary area list. Only changes of order or ownership
   update members, scripts and behavior styles. */
void __stdcall squad_set_orders(long squad_index, short order_index, long is_own_order);

/* Spawns the squads that are there from the start of the map. */
void __fastcall squad_spawn_on_map_start(void);

/* Initialize parents first and mark completed groups in handled_groups, one bit per group.
   Skip initialized or marked groups. With no valid scenario order, only a group already holding
   an order can inherit here. */
void __stdcall squad_group_initialize_orders(long group_index, dword *handled_groups);

/* Pass the order down to initialized groups and squads as inherited. A group's own protected order
   blocks an inherited change to its subtree. Individual squads keep even inherited protected orders. */
void __stdcall squad_group_propagate_orders(long group_index, short order_index, long is_own_order);

/* Each tick, refresh changed squads. Stagger active squad statistics across half a second.
   Check activity once a second and update group totals and orders every two seconds at tick offset 10. */
void __fastcall squad_update_all(void);

/* While AI is active, attempt actor_count spawns (NONE uses difficulty). A specific location
   allows at most one attempt. Once a placed vehicle accepts a spawn request, this call skips
   all remaining direct spawns and squad initialization. The vehicle calls back with from_vehicle
   set. collect_garbage requests cleanup before each actor is created. */
void __fastcall squad_spawn(
	short actor_count, long squad_index, short location_index, bool from_vehicle, bool collect_garbage);

#endif
