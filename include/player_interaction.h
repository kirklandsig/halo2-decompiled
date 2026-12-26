/* How player input reaches a unit, which nearby objects the player can use or pick up,
   and what the player carries to the next level. */

#ifndef PLAYER_INTERACTION_H
#define PLAYER_INTERACTION_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "player_action.h"

/* Higher priorities win. At equal priority the nearer object wins. The HUD uses these kinds for prompts. */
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

/* The search keeps its best offer in the reference at the start of s_player_action_target.
   The melee target that follows it competes separately. */
struct s_target_candidate
{
	short priority;  /* e_interaction_kind */
	union
	{
		byte flags;  /* e_interaction_weapon_flags */
		short seat_index;
	};
	long object_index;  /* NONE for no offer */
};
CHECK_SIZE(s_target_candidate, sizeof(s_player_action_target_reference));
CHECK_OFFSET(s_target_candidate, seat_index, 2);
CHECK_OFFSET(s_target_candidate, object_index, 4);

struct s_player_loadout;
struct s_game_options;

/* Applies a power-up to the player: overshield, healing, camouflage or the second timed effect. Success
   consumes it. Ignores items pending deletion or with no positive duration in ticks.
   The caller removes carried equipment even on failure. */
void __fastcall player_activate_powerup(long player_index, long object_index);

/* Tells whether the object of a target still exists and is of one of the types in the mask. */
bool __fastcall player_interaction_target_has_type(s_target_candidate *candidate, dword type_mask);

/* Makes the controls of a local player take their weapon choice from the unit again. */
void __fastcall player_reset_weapon_selection(long player_index);

/* Recounts deaths for the revert timer. Players awaiting their first spawn count as alive.
   In the port a player with only a kept unit counts as neither alive nor dead. */
void __fastcall players_update_dead_flags(void);

/* Looks up the player by identity in the game options. Returns NULL if absent. The first starting
   location selects the alternate loadout for the alternate representation. */
s_player_loadout *__fastcall player_get_saved_loadout(long player_index);

/* Called through g_object_deletion_callback_table. Clears local aim at a deleted object. For a biped or
   vehicle, also clears references to it as a current unit, previous unit or last shot target.
   The port also clears the kept unit if it was deleted. */
void __stdcall players_on_object_deleted(long object_index);

/* Gives the unit neutral controls that keep its present directions, while player input is off. */
void __fastcall unit_apply_idle_control(long unit_index);

/* Releases the unit, user and controller but keeps the player slot and records the departure tick. */
void __fastcall player_leave_game(long player_index);

/* Copies both loadouts to the next level's options. For the representation at the first start,
   saves weapons and grenades by player identity or clears the loadout if there is no unit.
   A seated player keeps only the two most recently readied weapons and the grenades.
   The port uses the kept unit when the player has no current unit. */
void __fastcall players_save_loadouts(s_game_options *options);

/* Clears unavailable choices in options (add main, add offhand, replace main, replace offhand).
   Checks weapons that cannot be put away and the carry limit. Riding blocks both hands. */
void __fastcall player_restrict_weapon_pickup_options(long player_index, long weapon_index, bool *options);

/* Asks the vehicle of a flip offer to turn upright, on a client through the host. Returns true if the offer
   still points to a vehicle to flip, even if the vehicle refuses or the client sends no request because the
   unit is not under local control. */
bool __fastcall player_interaction_flip_vehicle(long player_index, s_target_candidate *candidate);

/* Returns false for no unit or an empty hand. Otherwise returns the drop request's result, or true
   when a client asks the host. For hand actions, primary selects the main hand, false the offhand. */
bool __fastcall player_drop_hand_weapon(long player_index, bool primary);

/* Adds the clusters visible from each player's last known cluster to bits. Skips players with no
   known cluster. With local_only, includes only players assigned to a local user. */
void __fastcall players_add_visible_clusters(dword *bits, bool local_only);

/* Returns true if the unit puts the weapon away or the client asks the host. Requires an occupied
   hand and permission to keep the weapon in inventory. */
bool __fastcall player_put_away_hand_weapon(long player_index, bool primary);

/* Rechecks an unclaimed weapon for the chosen hand, preferring to add it before swapping.
   Returns true if the unit accepts the request or the client asks the host. */
bool __fastcall player_interaction_pick_up_weapon(
	long player_index, bool primary, s_target_candidate *candidate);

/* Returns true on requesting control use or seat entry, or on identifying a seat blocker.
   For a weapon trade, returns the unit's answer. Distributed clients skip trades and return false. */
bool __fastcall player_interaction_use_target(long player_index, s_target_candidate *candidate);

/* Checks and applies each player's submitted settings again after the teams in play change. */
void __fastcall players_reapply_configurations();

/* An invalid loadout leaves the unit unchanged and returns false. Otherwise replaces its weapons and
   grenades. If a weapon cannot be created or given, the unit keeps the rest and the call returns false. */
bool __fastcall unit_apply_loadout(s_player_loadout const *loadout, long unit_index);

/* Applies movement, aim, triggers and weapon choices to the unit and updates its motion sensor flag. */
void __fastcall player_apply_unit_controls(long player_index, long unit_index, s_player_action const *input);

/* Writes an s_player_action_target with the best nearby offer and a separate enemy in melee reach.
   The search considers up to 64 objects including attached children. A player whose unit has a
   parent, or who has no unit, gets NONE for both object indices. */
void __stdcall player_find_interaction_target(long player_index, void *output);

/* On foot, checks up to 16 nearby objects for weapons and equipment to touch. Children of crates and machines share
   that limit with the initial search results. */
void __stdcall player_touch_nearby_items(long player_index);

/* The caller rules out enemies. The player must be in front of the actor and aim within about
   37 degrees of its head. The heads must be less than one world unit apart and not coincident.
   Both must be able to replace their primary weapon with the other's. */
bool __stdcall player_can_trade_weapons(long player_index, long unit_index);

#endif
