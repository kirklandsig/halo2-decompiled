/* Describes how player input reaches a unit, which nearby objects the player can use
   or pick up and what the player carries to the next level. Also covers player departure,
   death flags, references to deleted objects, visibility and changes to player settings. */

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

/* The flags show whether each hand can add the weapon or swap for it. */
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

/* Tries to overcharge shields, heal the player or extend a timed effect. Success consumes the item.
   The timed effects are active camouflage and a second one (_equipment_second_timed_effect), whose timer
   counts down without changing the unit. _equipment_no_effect reports a pickup without granting a power.
   Skips items pending deletion or with nonpositive signed short tick counts. The caller always removes carried items. */
void __fastcall player_activate_powerup(long player_index, long object_index);

/* Tells whether the object of a target still exists and is of one of the types in the mask. */
bool __fastcall player_interaction_target_has_type(s_target_candidate *candidate, dword type_mask);

/* Makes local controls take their next weapon selection from the unit and cancels any switch on button release. */
void __fastcall player_reset_weapon_selection(long player_index);

/* Records whether any or all players are dead. The campaign's revert countdown, which takes the game
   back to a checkpoint, starts from these flags.
   Players awaiting their first spawn count as alive. After that, the port ignores
   players whose only unit is a campaign unit saved for a later spawn. */
void __fastcall players_update_dead_flags(void);

/* Returns the player's saved loadout from the game options, or NULL if the player's
   identity is absent. The first starting location selects the alternate loadout
   if its campaign player model (representation_index) is 1. Otherwise the game
   uses the default loadout, including when there are no starting locations. */
s_player_loadout *__fastcall player_get_saved_loadout(long player_index);

/* Clears local aim at a deleted object. For a biped or vehicle, also clears references
   to it as a current unit, previous unit or last shot target. The port also clears
   the kept unit if it was deleted. The game calls this through g_object_deletion_callback_table. */
void __stdcall players_on_object_deleted(long object_index);

/* Gives the unit neutral controls that preserve its facing, aim and look goals
   while player input is off. */
void __fastcall unit_apply_idle_control(long unit_index);

/* Releases the unit, user and controller but keeps the player slot and records the departure tick. */
void __fastcall player_leave_game(long player_index);

/* Copies both loadouts to the next level's options and updates the one selected by the first starting location.
   Saves weapons and grenades by player identity. Riders keep the two most recently readied weapons as primary and spare.
   The port uses the kept unit if necessary. Without a unit, the player loses the selected loadout. */
void __fastcall players_save_loadouts(s_game_options *options);

/* Clears unavailable choices in options (add main, add offhand, replace main, replace offhand).
   Checks weapons that cannot be put away and the carry limit. A unit attached to another object cannot take weapons. */
void __fastcall player_restrict_weapon_pickup_options(long player_index, long weapon_index, bool *options);

/* Tries to flip a vehicle and returns true if the flip offer still names a vehicle.
   A distributed client asks the host to flip it. The vehicle action checks whether it is overturned.
   Refusal or a distributed client sending no request for a nonlocal unit still counts as true. */
bool __fastcall player_interaction_flip_vehicle(long player_index, s_target_candidate *candidate);

/* Returns true if the unit accepts the drop request or a distributed client tries to send it to the host.
   The distributed client returns true even if the unit is not under local control and no request goes out.
   Returns false for no unit or an empty hand. For hand actions, primary selects
   the main hand when true and the offhand when false. */
bool __fastcall player_drop_hand_weapon(long player_index, bool primary);

/* Adds the regions of the level visible from each player's last known region to bits.
   Each region is called a cluster. Skips players with no known cluster.
   With local_only, includes only players assigned to a local user. */
void __fastcall players_add_visible_clusters(dword *bits, bool local_only);

/* Tries to put away the chosen weapon. The pickup check rejects the weapon already in that hand,
   so the call returns false. When the player releases the switch button, the caller then tries
   to drop the offhand weapon. */
bool __fastcall player_put_away_hand_weapon(long player_index, bool primary);

/* Returns true if the unit accepts the pickup request or a distributed client tries to send it to the host.
   The distributed client returns true even if the unit is not under local control and no request goes out.
   Rechecks that the weapon is unclaimed and that the chosen hand can take it.
   Prefers adding the weapon to swapping. A failed pickup can still drop a weapon. */
bool __fastcall player_interaction_pick_up_weapon(
	long player_index, bool primary, s_target_candidate *candidate);

/* Returns true if the player tries to use a control or enter a seat, finds the
   occupant of the requested seat or takes the other unit's weapon in a trade.
   Finding the occupant counts even when the player cannot enter the seat.
   A distributed client can return true even if the unit is not under local control and no request goes out.
   For a trade, returns the unit's answer. The player taking the offered weapon counts
   as success even if the other unit cannot take the player's weapon.
   Distributed clients skip trades and return false for them. */
bool __fastcall player_interaction_use_target(long player_index, s_target_candidate *candidate);

/* Checks and reapplies each player's submitted settings after the teams in play change.
   This can move a player to another team. */
void __fastcall players_reapply_configurations();

/* Returns true if the unit receives the saved loadout and every specified weapon.
   An invalid loadout leaves the unit unchanged and returns false. A valid loadout
   replaces its weapons and grenades. If a weapon cannot be created or given,
   the unit keeps the rest and the call returns false. */
bool __fastcall unit_apply_loadout(s_player_loadout const *loadout, long unit_index);

/* Applies movement, aim and triggers and updates the unit's motion sensor flag.
   Weapon choices require matching selection versions. */
void __fastcall player_apply_unit_controls(long player_index, long unit_index, s_player_action const *input);

/* Writes an s_player_action_target with the best nearby offer and a separate enemy in melee reach.
   The search considers up to 64 objects including attached children. A player whose unit has a
   parent, or who has no unit, gets NONE for both object indices. */
void __stdcall player_find_interaction_target(long player_index, void *output);

/* Tries to collect ammunition, weapons and equipment by touch for a unit without a parent.
   The 16-object limit includes children of crates and machines. */
void __stdcall player_touch_nearby_items(long player_index);

/* Returns true if the player and an AI unit qualify for a primary weapon trade offer.
   The caller rules out enemies. The player must stand in front and aim within about
   37 degrees of the actor's head. Head distance must be at least 0.0001 world units
   and less than one. Both must allow the swap. Even failure can request animations. */
bool __stdcall player_can_trade_weapons(long player_index, long unit_index);

#endif
