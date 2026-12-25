/* What players do with the things around them: the choice of the object to use, take, enter or turn over,
   picking up weapons, ammunition and power-ups, and the loadouts carried from one level to the next. */

#ifndef PLAYER_INTERACTION_H
#define PLAYER_INTERACTION_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "player_action.h"

// The HUD uses the same priorities to choose a prompt. Higher priorities win.
enum e_interaction_kind
{
	_interaction_none = 0,
	_interaction_weapon,
	_interaction_trade_weapons,
	_interaction_control,
	_interaction_friendly_occupied_seat,
	_interaction_available_seat,
	_interaction_boarding_seat,
	_interaction_objective_weapon,
	_interaction_flip_vehicle
};

/* For a weapon, the flags tell which hand can take it or swap for it. */
enum e_interaction_weapon_flags
{
	k_interaction_pickup_flag = 1 << 0,
	k_interaction_swap_flag = 1 << 1,
	k_interaction_second_hand_pickup_flag = 1 << 2,
	k_interaction_second_hand_swap_flag = 1 << 3
};

// The first part of s_player_action_target holds either weapon flags or a seat index.
struct s_target_candidate
{
	short priority;
	union
	{
		byte flags;
		short seat_index;
	};
	long object_index;
};
CHECK_SIZE(s_target_candidate, sizeof(s_player_action_target_reference));
CHECK_OFFSET(s_target_candidate, seat_index, 2);
CHECK_OFFSET(s_target_candidate, object_index, 4);

struct s_player_loadout;
struct s_tail_transfer_options;

/* A successful activation consumes the item. The caller removes carried equipment even on failure. */
void __fastcall player_activate_powerup(long player_index, long object_index);

/* Tells whether the object of a target still exists and is of one of the types in the mask. */
bool __fastcall player_interaction_target_has_type(s_target_candidate *candidate, dword type_mask);

/* Makes the controls of a local player take their weapon choice from the unit again. */
void __fastcall player_reset_weapon_selection(long player_index);

/* Initial spawns count as alive. In the port a kept unit also prevents a death report. */
void __fastcall players_update_dead_flags(void);

// The first starting location selects the representation whose loadout carries across levels.
struct s_scenario_starting_location_view
{
	byte unknown00[0x2c];
	short representation_index;
	byte unknown2e[0x34 - 0x2e];
};
CHECK_SIZE(s_scenario_starting_location_view, 0x34);

struct s_scenario_starting_locations_view
{
	byte unknown000[0x100];
	long starting_location_count;
	s_scenario_starting_location_view *starting_locations;
};
CHECK_OFFSET(s_scenario_starting_locations_view, starting_locations, 0x104);

/* Finds the loadout that the game options hold for a player by its identifier, or NULL. */
s_player_loadout *__fastcall player_get_saved_loadout(long player_index);

/* For a deleted biped or vehicle, clears player references to it as a current unit, previous unit or last
   shot target. For any object, clears local aim at it. Listed in g_object_deletion_callback_table. */
void __stdcall players_on_object_deleted(long object_index);

/* Gives the unit neutral controls that keep its present directions, while player input is off. */
void __fastcall unit_apply_idle_control(long unit_index);

/* Detaches the player from the unit, releases the user and controller slots and records the departure
   time. */
void __fastcall player_leave_game(long player_index);

/* The first starting location selects which loadout to update for the next level. */
void __fastcall players_save_loadouts(s_tail_transfer_options *options);

/* Riding blocks both hands. */
void __fastcall player_restrict_weapon_pickup_options(long player_index, long weapon_index, bool *options);

/* Makes the player turn over the target vehicle, or asks the host to; false if that is not the target. */
bool __fastcall player_interaction_flip_vehicle(long player_index, s_target_candidate *candidate);

/* Makes the player's unit drop the weapon in one hand, or asks the host to; false if the hand is empty. */
bool __fastcall player_drop_hand_weapon(long player_index, bool primary);

/* Adds to the mask the clusters visible from where each player is, or from the local players only. */
void __fastcall players_add_visible_clusters(dword *bits, bool local_only);

/* Makes the player's unit put away the weapon in one hand if it may, or asks the host to. */
bool __fastcall player_put_away_hand_weapon(long player_index, bool primary);

/* Makes the player's unit take the target weapon with the given hand, or asks the host to. */
bool __fastcall player_interaction_pick_up_weapon(
	long player_index, bool primary, s_target_candidate *candidate);

/* Requests control use, seat entry or a weapon trade. A blocked seat also returns true if a blocker is
   identified, even though the player does not enter. Distributed clients skip trades. */
bool __fastcall player_interaction_use_target(long player_index, s_target_candidate *candidate);

/* Applies to every player its own stored configuration once more; called after the teams in play change. */
void __fastcall players_reapply_configurations();

/* An invalid loadout leaves the unit unchanged and returns false. Otherwise replace its weapons and
   grenades. If a weapon cannot be created or given, the unit keeps the rest and the call returns false. */
bool __fastcall unit_apply_loadout(s_player_loadout const *loadout, long unit_index);

/* Turns the action of a player into controls for its unit: directions, movement, triggers and weapons. */
void __fastcall player_apply_action_to_unit(long player_index, long unit_index, s_player_action const *input);

/* Finds the best thing near the player to use, take, enter or flip, and the enemy in melee reach. The
   output is an s_target_candidate followed by the index of that enemy. A player who rides finds
   nothing. */
void __stdcall player_find_interaction_target(long player_index, void *output);

/* Checks up to 16 nearby objects for weapons and equipment to touch. Children of crates and machines share
   that limit with the initial search results. */
void __stdcall player_touch_nearby_items(long player_index);

#endif
