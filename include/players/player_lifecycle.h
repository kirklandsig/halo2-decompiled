/* Manages players on local and remote machines, their controls and their units.
   Checks when players can spawn, return to a teammate or save a checkpoint.
   Also supplies appearance values to tags and requests screen flashes for pickups.
   Start with s_players_globals, then the last two functions, which the game loop calls each running tick.

   A BSP is one section of the level, and only one is loaded at a time. An object's root is the top of its chain
   of parents, such as the vehicle for its driver, or the object itself. A distributed client is a machine that
   leaves the decisions of the game to the host. */

#ifndef PLAYER_LIFECYCLE_H
#define PLAYER_LIFECYCLE_H

#include "base_definitions.h"
#include "globals.h"
#include "machine_address.h"

/* What holds back a cooperative respawn, in s_players_globals::respawn_block_reason. The heads-up display (HUD)
   has messages for a blocking unit, enemies and an airborne teammate. It also has a message for _respawn_blocked_unused
   (7), which the game never sets. The reason for that extra message is unknown. */
enum e_respawn_block_reason
{
	_respawn_clear = 0,
	_respawn_blocked_by_cutscene = 2,
	_respawn_blocked_by_delay,
	_respawn_blocked_by_unit,  /* any active unit throws a grenade, strikes in melee or still plays its death animation */
	_respawn_blocked_by_enemies,
	_respawn_blocked_by_airborne_teammate,  /* another teammate on the ground still allows a respawn */
	_respawn_blocked_unused,  /* nothing sets this value */
	_respawn_blocked_by_revert
};

/* The game state keeps one of these per map. g_local_player_assignments points at its start.
   The game loop reads the death flags through s_local_player_assignments. */
struct s_players_globals
{
	long player_count;  /* Players in the game. A departed player who keeps a slot does not count,
	                    but rejoining adds one even if the session record says the player has left. */
	/* players_update_dead_flags sets both for the revert countdown. */
	bool every_player_is_dead;
	bool any_player_dead;
	byte control_disabled;  /* by a script or a cutscene */
	byte allows_look_only;  /* A local player can only turn the view. Use and weapon switch can still report
	                           a release if the game has not consumed the press. */
	short user_count;
	short bound_gamepad_count;
	/* Player handles, or NONE for unassigned users and controllers. */
	long players_by_user[k_local_player_limit];
	long controller_player_indices[k_local_player_limit];

	/* Each set bit marks a valid address in the same slot. */
	dword machine_valid_mask;
	s_machine_address machine_addresses[k_variant_player_limit];
	bool local_machine_valid;  /* the local address is known */
	s_machine_address local_machine_address;
	byte unknown97;
	long local_machine_index;  /* Slot of the local address, or NONE without a match. A new list without the
	                           address leaves the old index. */

	short respawn_block_reason;  /* e_respawn_block_reason */
	bool is_respawn_pending;
	bool bypass_respawn_checks;  /* A retry skips the delay, revert and danger checks. It still waits for cutscenes to end
	                             and for a teammate who passes the airborne check. */
	long respawn_delay_ticks;  /* remaining, paused during cutscenes */

	short bsp_switch_trigger_index;  /* The trigger that requests a move to another part of the level.
	                                    NONE initially and after relocation. A request to revert leaves it set.
	                                    Loading the checkpoint then brings back the saved value. */
	short bsp_switch_ticks;  /* counts ticks toward forgetting the triggering player, including the request tick */
	long bsp_switch_player_index;  /* The player who asked for the move. Starts at zero, so only the trigger index
	                               shows a request. A timeout sets the player to NONE and keeps the trigger. */
	long reserved_unit_index;  /* unit held for respawn after relocation failed, or NONE */
	byte unknownb0[0x130 - 0xb0];
};
CHECK_SIZE(s_players_globals, 0x130);
CHECK_OFFSET(s_players_globals, every_player_is_dead, 4);
CHECK_OFFSET(s_players_globals, any_player_dead, 5);
CHECK_OFFSET(s_players_globals, control_disabled, 6);
CHECK_OFFSET(s_players_globals, respawn_delay_ticks, 0xa0);
CHECK_OFFSET(s_players_globals, bsp_switch_trigger_index, 0xa4);
CHECK_OFFSET(s_players_globals, bsp_switch_ticks, 0xa6);
CHECK_OFFSET(s_players_globals, bsp_switch_player_index, 0xa8);
CHECK_OFFSET(s_players_globals, reserved_unit_index, 0xac);

struct s_player_appearance;
struct s_player_action;
struct s_player_settings_block;
struct s_session_player;

/* Set while the current map restarts. Active players rejoin in their old slots. */
extern bool g_main_map_restart_in_progress;

/* Allocates the player pool and globals and clears the local user and controller mappings. */
void players_allocate_state(void);

/* Clears the pointers to the player pool and player globals. */
void players_clear_storage_references(void);

/* Resets the player records, local mappings and AI player links for a new map. A map restart keeps them. */
void players_reset_on_map_load(void);

/* Invalidates the player pool and clears the mappings and AI player links. A map restart keeps them. */
void players_deactivate_on_map_unload(void);

/* Writes the appearance value for a tag function's name and returns true if player_index is not NONE.
   The name is a string ID. An unknown name gives 0 and still returns true.
   Without a player the value is 0 and the result is false. */
bool __fastcall player_get_function_value(long player_index, long name, real *value);

/* Writes the requested appearance value and always returns true.
   The emblem's foreground index is divided by 64 and its background index by 32.
   Bit 0 of s_player_appearance::emblem_flags gives 1 when clear and 0 when set.
   Bits 1 and 2 of the same field give -1 when clear and 1 when set.
   _hud_function_appearance_one gives 1. Unknown names give 0. */
bool __fastcall player_appearance_get_function_value(
	long name, s_player_appearance const *appearance, real *value);

/* Clears input and targets and sets the weapon slots, grenade type and zoom level to NONE. */
void __fastcall player_action_initialize(s_player_action *action);

/* Returns true if the action passes the input range, slot and target index checks.
   Both weapon pressures must be finite. Only the main pressure must be between 0 and 1.
   A nonzero targeting score or weight flag bit 0 requires an aim object index.
   Any interaction except none requires an object index. The objects themselves are not looked up,
   and the melee target goes unchecked. */
bool __fastcall player_action_input_has_valid_values(s_player_action const *action);

/* Returns the first local user slot with a player, or NONE. */
long __fastcall first_user_with_a_player(void);

/* Returns the next local user slot with a player, starting at the first for NONE, or NONE after the last. */
long __fastcall next_user_with_a_player(long user_index);

/* Returns the full player index. Supply an occupied slot or NONE, which stays NONE.
   The high half is the salt that identifies the current occupant of the slot. */
long __fastcall player_index_from_absolute_index(long slot_index);

/* Returns the player that controls a unit, or NONE if there is none or the object is not a unit. */
long __fastcall unit_get_player_index(long unit_index);

/* Returns true and writes the first matching unit's index if a player unit has a depleted shield.
   A depleted shield holds back a checkpoint.
   Both checkpoint tests leave unit_index untouched when they return false. */
bool __stdcall players_find_shield_depleted_unit(long *unit_index);

/* Returns true and reports the first player unit that blocks a checkpoint because
   its root is outside the loaded level (the BSP) or it is airborne.
   Outside the BSP, reports the player's unit even for a rider. Inside, an unattached
   biped counts as soon as its airborne flag is set. A vehicle needs positive airborne ticks.
   A rider inside counts only in an airborne vehicle that allows rider fall damage.
   Reports the immediate parent even if the vehicle is farther up the chain. */
bool __stdcall players_find_ungrounded_unit(long *unit_index);

/* Requests a two-second screen flash for a local player who picks up a shield overcharge. */
void __fastcall player_request_shield_overcharge_flash(long player_index);

/* Requests a two-second screen flash for a local player who picks up camouflage. */
void __fastcall player_request_camouflage_flash(long player_index);

/* Requests a two-second screen flash at half strength for a local player whose health a pickup restores. */
void __fastcall player_request_healing_flash(long player_index);

/* Assigns a local user slot or releases it for NONE. The slot must be free or already belong to this player.
   The player gives up the old slot first. The new slot's controls and
   first-person view follow the player's unit. */
void __stdcall player_set_local_user(long player_index, long user_index);

/* Assigns a controller or releases it for NONE. Updates the controller map and count.
   The requested controller must be free or already belong to this player. */
void __stdcall player_update_controller_binding(long player_index, long controller_index);

/* Returns true if the player spawns or a distributed client accepts the spawn without creating a unit.
   Restores a living campaign unit or places a reserved or new one. The port keeps the unit if placement beside a teammate fails.
   Success grants one second of protection, reducing damage from other players in a match to one tenth. */
bool __stdcall player_spawn_unit(long player_index);

/* Sets the local machine address, or clears it for NULL. A change of address,
   validity or machine index releases all local users and controllers.
   Players on the matching machine then take theirs. */
void __fastcall players_set_local_machine(s_machine_address const *machine_address);

/* Changes the unit under player control, or detaches it for NONE. Updates the local controls and
   first-person view. In a match the new unit starts with the player's maximum shield.
   Does nothing if the unit is unchanged. */
void __fastcall player_set_unit(long player_index, long unit_index);

/* Detaches the unit, user and controller, frees the slot and tells objects the player is gone.
   In a match, updates the results. The distributed host marks the player's simulation entity for update
   if it owns the entity. */
void __fastcall player_release_slot(long player_index);

/* Swaps two slots, either of which may be empty. Match statistics follow the swap, except on distributed
   clients, which leave them to the host. The game engine in a match and the AI in the campaign receive each
   moved player's new index. */
void __fastcall players_swap_slots(long first_slot_index, long second_slot_index);

/* Replaces the machine list and updates each player's machine index by matching addresses.
   Players keep their slots in the player pool. Copies all 16 addresses.
   Each set bit in valid_mask selects a machine. Players whose machines disappeared leave the game. */
void __fastcall players_set_machines(dword valid_mask, s_machine_address const *addresses);

/* Keeps the submitted settings and applies a verified copy. Reports team and handicap
   changes to the game engine and updates the unit's appearance. A team change can kill the unit. */
void __stdcall player_set_configuration(long player_index, s_player_settings_block const *configuration);

/* Resets the player's life and copies identity, machine and settings from the session.
   If the record names this machine, binds its local user and controller. A record marked as having left
   gets no machine index and uses the current game tick as the departure time.
   Pass true for initial_spawn to await a first spawn, false when rejoining. */
void __stdcall player_initialize_from_record(long player_index, bool initial_spawn, s_session_player const *record);

/* Updates player timers, BSP switch requests, pickups and hints late in the tick. Unless this machine is a
   distributed client, it marks a unit for death after more than half a second of detected time outside the world.
   It requests fatal damage when the teleporter warning reaches three seconds unless death is already pending.
   The warning falls by one tick per tick without a block. Distributed clients skip the damage. */
void __fastcall players_late_update(void);

/* Updates connections and spawns, rechecking multiplayer respawns in random order.
   input is the tick's s_simulation_tick_controls, whose player mask selects the actions to validate and process.
   A local player without an active unit can respond to a prompt to boot a betrayer. */
void __stdcall players_update_spawns_and_actions(byte const *input);

#endif
