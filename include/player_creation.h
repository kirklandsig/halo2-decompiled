/* Adds players to a running game, brings players back who left or whose map is reset, and moves the
   players when the game switches to another part of the level (a structure BSP). */

#ifndef PLAYER_CREATION_H
#define PLAYER_CREATION_H

struct s_player_creation_record;

/* Restores a returning player in the old slot and notifies the game engine. The simulation adds the player
   only if it is initialized and is not loading a saved game. */
void __stdcall player_rejoin(long player_index, s_player_creation_record const *record);

/* Returns the new player's handle, or -1 for an occupied or out-of-range slot. A player who has left only
   reserves a slot. Notify the AI and game engine of active players and the simulation when ready. */
long __fastcall player_create(long player_index, s_player_creation_record const *record);

/* Makes the players anew in their slots before the map is reset, keeping identity, machine and
   configuration. */
void __fastcall players_prepare_for_map_reset();

/* After a trigger volume switches the structure BSP, the scenario can shift all players and their vehicles
   together, then regroup the other players. */
void players_relocate_after_bsp_load();

#endif
