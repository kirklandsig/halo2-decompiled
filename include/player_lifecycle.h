/* Manages players on local and remote machines, their controls and their units.
   Checks when players can spawn, return to a teammate or save a checkpoint.
   Also supplies appearance values to tags and requests screen flashes for pickups. */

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
	_respawn_blocked_by_unit,  /* attacking or dying */
	_respawn_blocked_by_enemies,
	_respawn_blocked_by_airborne_teammate,  /* another teammate on the ground still allows a respawn */
	_respawn_blocked_unused,  /* nothing sets this value */
	_respawn_blocked_by_revert
};

/* The game state keeps one of these per map. g_local_player_assignments points at its start.
   The game loop reads the death flags through s_local_player_assignments. */
struct s_players_globals
{
	long player_count;  /* Leaving subtracts one. Creation skips a departed player who reserves a slot.
	                    Rejoining adds one even if the session record says the player has left. */
	/* players_update_dead_flags sets both for the revert countdown. */
	bool every_player_is_dead;
	bool any_player_dead;
	byte control_disabled;  /* by a script or a cutscene */
	byte allows_look_only;  /* local input keeps only yaw and pitch */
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
	long local_machine_index;  /* NONE until the address matches an entry */

	short respawn_block_reason;  /* e_respawn_block_reason */
	bool is_respawn_pending;
	bool bypass_respawn_checks;  /* retry without the delay or danger checks, still wait for cutscenes */
	long respawn_delay_ticks;  /* remaining, paused during cutscenes */

	short bsp_switch_trigger_index;  /* NONE when no move is pending */
	short bsp_switch_ticks;  /* counts ticks toward forgetting the triggering player, including the request tick */
	long bsp_switch_player_index;  /* who triggered the move, cleared to NONE on timeout */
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
   The foreground index is divided by 64 and the background index by 32.
   Bit 0 gives 1 when clear and 0 when set. Bits 1 and 2 give -1 when clear and 1 when set.
   _hud_function_appearance_one gives 1. Unknown names give 0. */
bool __fastcall player_appearance_get_function_value(
	long name, s_player_appearance const *appearance, real *value);

/* Clears input and targets and sets the weapon slots, grenade type and zoom level to NONE. */
void __fastcall player_action_initialize(s_player_action *action);

/* Returns true if the action passes the checks on input ranges, slot numbers and target references.
   Both weapon pressures must be finite, and the main pressure must be between 0 and 1.
   A nonzero targeting score or weight flag bit 0 needs a target. */
bool __fastcall player_action_input_has_valid_values(s_player_action const *action);

/* Returns the first local user slot with a player, or NONE. */
long __fastcall first_user_with_a_player(void);

/* Returns the next local user slot with a player, starting at the first for NONE, or NONE after the last. */
long __fastcall next_user_with_a_player(long user_index);

/* Returns the full player index for an occupied pool slot. NONE stays NONE.
   The high half is the salt that identifies the current occupant of the slot. */
long __fastcall player_index_from_absolute_index(long slot_index);

/* Returns the player that controls a unit, or NONE if there is none or the object is not a unit. */
long __fastcall unit_get_player_index(long unit_index);

/* Returns true and writes the first matching unit's index if a player unit has a depleted shield.
   A depleted shield holds back a checkpoint.
   Both checkpoint tests leave unit_index untouched when they return false. */
bool __stdcall players_find_shield_depleted_unit(long *unit_index);

/* Returns true if a player unit holds back a checkpoint because it is in the air or its root is outside
   the loaded part of the level (the structure BSP). Reports the first such unit.
   If the root is outside, writes the player's unit index even for a rider.
   Inside the BSP, writes the unit's index if it is airborne and has no parent.
   A rider inside the BSP counts only in an airborne vehicle whose tag lets falls hurt its riders.
   In that case it writes the index of the unit's parent object. */
bool __stdcall players_find_ungrounded_unit(long *unit_index);

/* Requests a two-second screen flash for a local player who picks up a shield overcharge. */
void __fastcall player_request_shield_overcharge_flash(long player_index);

/* Requests a two-second screen flash for a local player who picks up camouflage. */
void __fastcall player_request_camouflage_flash(long player_index);

/* Requests a two-second screen flash at half strength for a local player whose health a pickup restores. */
void __fastcall player_request_healing_flash(long player_index);

/* Gives a player a local user slot, or takes it away for NONE, and points the controls and the
   first-person view of the slot at the player's unit. A player that has another slot gives that up
   first. */
void __stdcall player_set_local_user(long player_index, long user_index);

/* Assigns a controller or releases it for NONE. Updates the controller map and count. */
void __stdcall player_update_controller_binding(long player_index, long controller_index);

/* Returns true if the player spawns or a distributed client accepts the spawn while waiting for the host
   to supply the unit. Restores a living campaign unit or places a reserved or new unit at a spawn point.
   Success sets the spawn protection timer to one second. In a match, the timer reduces damage from
   other players to one tenth while it runs. */
bool __stdcall player_spawn_unit(long player_index);

/* Sets which machine is the local one, NULL for none. When that changes, all players lose their local
   users and controllers, and the players of the local machine take theirs. */
void __fastcall players_set_local_machine(s_machine_address const *machine_address);

/* Changes the unit under player control, or detaches it for NONE. Updates the local controls and
   first-person view. Does nothing if the unit is unchanged. */
void __fastcall player_set_unit(long player_index, long unit_index);

/* Detaches the unit, user and controller, frees the slot and tells objects the player is gone.
   In a match, also updates the simulation and game results. */
void __fastcall player_release_slot(long player_index);

/* Swaps two slots, either of which may be empty. Match statistics follow the swap, except on distributed
   clients, which leave them to the host. The game engine in a match and the AI in the campaign receive each
   moved player's new index. */
void __fastcall players_swap_slots(long first_slot_index, long second_slot_index);

/* Replaces the machine list and updates each player's machine index by matching addresses.
   Players keep their slots in the player pool. Copies all 16 addresses.
   Each set bit in valid_mask selects a machine. Players whose machines disappeared leave the game. */
void __fastcall players_set_machines(dword valid_mask, s_machine_address const *addresses);

/* Keeps the submitted s_player_settings_block and a verified copy. Reports team and handicap changes
   to the game engine and updates the unit's appearance. */
void __stdcall player_set_configuration(long player_index, s_player_settings_block const *configuration);

/* Resets the player's life and copies identity, machine and settings from the session. Binds local
   controls on this machine. Creation sets initial_spawn to wait for a first spawn. Rejoining clears it. */
void __stdcall player_initialize_from_record(long player_index, bool initial_spawn, s_session_player const *record);

/* Updates player timers, BSP switch requests, pickups and hints late in the tick. */
void __fastcall players_late_update(void);

/* Updates connections and spawns, rechecking multiplayer respawns in random order. The player mask
   in the supplied s_simulation_tick_controls selects actions to validate and apply. A local player
   without an active unit can respond to a prompt to boot a betrayer. */
void __stdcall players_update_spawns_and_actions(byte const *input);

#endif
