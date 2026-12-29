/* Changes to the players of a network game as they join, leave, swap slots or change settings. Two lists follow the same
   changes. The simulation watcher keeps a collection of 16 slots (simulation_player_collection_...), and the game keeps
   its own player records (the other functions). Leaving reserves a slot until removal, so that the player can come back.
   The game checks the player's key before it changes an occupied slot. */

#ifndef SIMULATION_PLAYER_UPDATES_H
#define SIMULATION_PLAYER_UPDATES_H

/* The first two fields of an s_simulation_player_update in simulation_view_records.h are the player's slot
   and 12-byte key. Together they form an s_simulation_player_identity. */
struct s_simulation_player_identity;
struct s_simulation_player_collection;
struct s_simulation_player_update;

/* Frees the slot of a player who left. Returns true if the key still matches such a player and the slot was freed. */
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

/* Marks a player as having left the game. Returns true if the key still matches an active player. */
bool __fastcall simulation_player_leave_if_present(const s_simulation_player_identity *identity);

/* Swaps two player slots whose players have left or that are empty, if both keys match the update. The key
   of an empty slot is all zeros. False if both are empty. */
bool __fastcall simulation_player_swap_slots(const s_simulation_player_update *update);

/* Applies settings only if the slot is occupied and its key still matches. Returns true on a match. */
bool __stdcall simulation_player_set_configuration(const s_simulation_player_update *update);

/* Adds a player to an empty slot or readmits the player who left it. An occupied slot must belong to a departed player with
   the same key, and no other slot may have that key. An active player needs a known machine, a user slot from 0 to 3 and a
   controller from 0 to 3. The game rejects a user slot or controller already assigned to another player on the same
   machine. It checks local assignments, which are NONE for remote players. Departed players reserve only a slot.
   Returns false if any of this fails. */
bool __stdcall simulation_player_add_or_rejoin(const s_simulation_player_update *update);

#endif
