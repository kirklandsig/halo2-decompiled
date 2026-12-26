/* Players joining or returning to a game, keeping their slots across a map reset and regrouping
   when a trigger takes them to another part of the level (a structure BSP). */

#ifndef PLAYER_CREATION_H
#define PLAYER_CREATION_H

struct s_session_player;

/* Restores a returning player in the old slot and notifies the game engine. The simulation adds the player
   only if it is initialized and is not loading a saved game. */
void __stdcall player_rejoin(long player_index, s_session_player const *record);

/* Returns the new player's handle, or NONE for an occupied or out-of-range slot. A player who has left only
   reserves a slot. For active players, notifies the AI, the game engine and, when ready, the simulation. */
long __fastcall player_create(long slot_index, s_session_player const *record);

/* Rejoins active players in place with their submitted settings. Unless the simulation is restarting,
   marks every occupied slot as waiting for its first spawn. */
void __fastcall players_prepare_for_map_reset();

/* A switch trigger can move each vehicle or player on foot by the same offset, then regroup everyone
   except the triggering player. Even without a trigger, clears player clusters and updates death flags. */
void players_relocate_after_bsp_load();

#endif
