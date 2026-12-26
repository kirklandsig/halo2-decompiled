/* Player records at game startup, map changes and shutdown. */

#ifndef PLAYER_LIFECYCLE_H
#define PLAYER_LIFECYCLE_H

#include "base_definitions.h"
#include "machine_address.h"

/* The globals the players share (0x130 bytes). globals.h declares them as s_index_table. */
struct s_players_globals
{
	long player_count;
	byte unknown04[2];
	byte control_disabled;  /* by a script or a cutscene */
	byte allows_look_only;
	short user_count;
	short bound_gamepad_count;
	long players_by_user[4];
	long controller_player_indices[4];
	/* the machines in the game: a bit for each one that is present, and their addresses */
	dword machine_valid_mask;
	s_machine_address machine_addresses[16];
	bool local_machine_valid;
	s_machine_address local_machine_address;
	byte unknown97;
	long local_machine_index;
	/* why the cooperative respawn waits: 0 nothing, 2 a cutscene, 3 the delay, 4 a unit that attacks or
	   dies, 5 an enemy threat, 6 a teammate in the air, 8 a revert of the game */
	short respawn_block_reason;
	bool is_respawn_pending;
	bool bypass_respawn_checks;
	long respawn_delay_ticks;
	short bsp_switch_trigger_index;
	short bsp_switch_ticks;
	long bsp_switch_player_index;
	long reserved_unit_index;
	byte unknownb0[0x130 - 0xb0];
};
CHECK_SIZE(s_players_globals, 0x130);
CHECK_OFFSET(s_players_globals, control_disabled, 6);
CHECK_OFFSET(s_players_globals, respawn_delay_ticks, 0xa0);
CHECK_OFFSET(s_players_globals, bsp_switch_trigger_index, 0xa4);
CHECK_OFFSET(s_players_globals, bsp_switch_ticks, 0xa6);
CHECK_OFFSET(s_players_globals, bsp_switch_player_index, 0xa8);
CHECK_OFFSET(s_players_globals, reserved_unit_index, 0xac);

struct s_player_appearance;
struct s_player_action;
struct s_player_creation_record;

/* Allocates the player pool and globals and clears the local user and controller mappings. */
void players_allocate_state(void);

/* Clears the pointers to the player pool and player globals. */
void players_clear_storage_references(void);

/* Resets the player records, local mappings and AI player links for a new map. A map restart keeps them. */
void players_reset_on_map_load(void);

/* Invalidates the player pool and clears the mappings and AI player links. A map restart keeps them. */
void players_deactivate_on_map_unload(void);

/* Gets a value of a player's appearance for a tag function, by the string id of the function's name.
   Without a player the value is 0 and the result false. */
bool __fastcall player_get_function_value(long player_index, long name, real *value);

bool __fastcall player_appearance_get_function_value(
	long name, s_player_appearance const *appearance, real *value);

/* Clears an action: no input, no target and no change of weapons, grenades or zoom. */
void __fastcall player_action_initialize(s_player_action *action);

/* Checks input ranges, slot numbers and target references. Both weapon pressures must be finite, but only
   the main pressure must be between 0 and 1. A nonzero targeting score or weight flag bit 0 needs a
   target. */
bool __fastcall player_action_input_has_valid_values(s_player_action const *action);

/* Returns the first local user slot with a player, or NONE. */
long __fastcall players_first_active_local_player(void);

/* Returns the next local user slot with a player, starting at the first for NONE, or NONE after the last. */
long __fastcall players_next_active_local_player(long index);

/* Returns the full index, with its salt, of the player at a slot of the pool. */
long __fastcall player_index_from_absolute_index(long index);

/* Returns the player that controls a unit, or NONE if there is none or the object is not a unit. */
long __fastcall unit_get_player_index(long unit_index);

/* Finds the first player unit with a depleted shield, which holds back a checkpoint. */
bool __stdcall players_find_shield_depleted_unit(long *unit_index);

/* Finds the first player unit that holds back a checkpoint because it is in the air or outside the BSP.
   For a rider of an airborne vehicle that its riders can fall from, the index is that of the unit's
   parent object. */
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

/* Gives a player a local controller, or takes it away for NONE, and keeps the controller map and count
   right. */
void __stdcall player_update_controller_binding(long player_index, long controller_index);

/* Restores a living unit kept for the campaign player or uses a reserved or new unit at a spawn point. */
bool __stdcall player_spawn_unit(long player_index);

/* Sets which machine is the local one, NULL for none. When that changes, all players lose their local
   users and controllers, and the players of the local machine take theirs. */
void __fastcall players_set_local_machine(s_machine_address const *machine_address);

/* Moves a player to another unit, or to none: unlinks the old unit, links the new one and tells the
   player's controls and first-person view. */
void __fastcall player_set_unit(long player_index, long unit_index);

/* Detaches the unit, user and controller, releases the player record and notifies the game engine. */
void __fastcall player_release_slot(long player_index);

/* Swaps two slots, either of which may be empty. Match statistics follow the slot swap. The game engine
   and AI receive each moved player's new index. */
void __fastcall players_swap_slots(long first, long second);

/* Replaces the list of up to 16 machines. Players follow their machine's address to its new index, and the
   players of machines that are gone leave the game. */
void __fastcall players_set_machines(dword valid_mask, s_machine_address const *addresses);

/* Stores the settings of a player, both as given and corrected, and tells the game engine when the team or
   the handicap changes. The player's unit takes on the new appearance. */
void __stdcall player_set_configuration(long player_index, dword const *configuration);

/* Fills in the record of a new or returning player: its identity, machine and settings, and its local user
   and controller if it plays on this machine. With reuse set, the player counts as not having spawned
   yet. */
void __stdcall player_initialize_from_record(long index, bool reuse, s_player_creation_record const *record);

/* Updates player timers, BSP switch requests, pickups and hints late in the tick. */
void __fastcall players_late_update(void);

/* Updates connections and spawns, rechecking multiplayer respawns in random order. Applies valid input to
   controllable units. A local player without control can respond to a prompt to boot a betrayer. */
void __stdcall players_update_spawns_and_actions(byte const *input);

extern bool g_main_map_restart_in_progress;

#endif
