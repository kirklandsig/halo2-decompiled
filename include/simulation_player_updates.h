/* The simulation watcher tracks 16 player slots as players join, leave, swap slots or change settings. */

#ifndef SIMULATION_PLAYER_UPDATES_H
#define SIMULATION_PLAYER_UPDATES_H

struct s_simulation_player_identity;
struct s_simulation_player_collection;
struct s_simulation_player_update;

/* Frees the slot of the player of an update, if the key matches and the player has left the game. */
bool __fastcall simulation_player_remove_if_left(const s_simulation_player_identity *identity);

void __fastcall simulation_player_collection_clear(s_simulation_player_collection *collection);

/* Adds every player of the game to an empty collection. One who has left keeps only the key and the time. */
void __fastcall simulation_player_collection_build(s_simulation_player_collection *collection);

/* Makes the update that swaps two slots, which may be empty, and carries it out on the collection. */
void __fastcall simulation_player_collection_swap(
	s_simulation_player_collection *collection, long player_index, s_simulation_player_update *update,
	long other_index);

/* Marks the player of an update as having left the game, if the key matches and the player is still in it. */
bool __fastcall simulation_player_leave_if_present(const s_simulation_player_identity *identity);

/* Swaps two player slots whose players have left or that are empty, if both keys match the update. The key
   of an empty slot is all zeros. False if both are empty. */
bool __fastcall simulation_player_swap_slots(const s_simulation_player_update *update);

bool __stdcall simulation_player_set_configuration(const s_simulation_player_update *update);

/* Adds a player or readmits a matching player who left. */
bool __stdcall simulation_player_add_or_rejoin(const s_simulation_player_update *update);

#endif
