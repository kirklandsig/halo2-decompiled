/* The simulation watcher tracks 16 player slots as players join, leave, swap slots or change settings. */

#ifndef SIMULATION_PLAYER_UPDATES_H
#define SIMULATION_PLAYER_UPDATES_H

struct s_simulation_player_identity;
struct s_simulation_player_collection;
struct s_simulation_player_update;

/* Returns true if the key still matches a player who left and the slot was freed. */
bool __fastcall simulation_player_remove_if_left(const s_simulation_player_identity *identity);

/* Empties the watcher's slots and sets their times and input indices to NONE. */
void __fastcall simulation_player_collection_clear(s_simulation_player_collection *collection);

/* Copies all players to an empty collection. For a player who left, keeps only the key and time. */
void __fastcall simulation_player_collection_build(s_simulation_player_collection *collection);

/* Builds and applies a swap of two slots, either of which may be empty. The keys, occupancy and
   departure records move. The machine, input assignments and settings stay with each slot. */
void __fastcall simulation_player_collection_swap(
	s_simulation_player_collection *collection, long player_index, s_simulation_player_update *update,
	long other_index);

/* Returns true if the key still matches an active player and marks that player as having left. */
bool __fastcall simulation_player_leave_if_present(const s_simulation_player_identity *identity);

/* Swaps two player slots whose players have left or that are empty, if both keys match the update. The key
   of an empty slot is all zeros. False if both are empty. */
bool __fastcall simulation_player_swap_slots(const s_simulation_player_update *update);

/* Applies settings only if the slot is occupied and its key still matches. Returns true on a match. */
bool __stdcall simulation_player_set_configuration(const s_simulation_player_update *update);

/* Adds a player or readmits a matching player who left. Rejects duplicate keys. On a known machine,
   the user slot and controller must each be 0 to 3. The conflict test checks local bindings,
   which are NONE for remote players. Departed players reserve only a slot. */
bool __stdcall simulation_player_add_or_rejoin(const s_simulation_player_update *update);

#endif
