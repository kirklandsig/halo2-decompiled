/* What the game state does when a map or a structure BSP begins: it fills in the header that every save
   carries. */

#ifndef GAME_STATE_LIFECYCLE_H
#define GAME_STATE_LIFECYCLE_H

/* Forgets the saves of the last map and fills in the header for the new one: the layout checksum, address
   and version that a save must share, the map's name and identifier, and the options of the game. */
void game_state_map_begin(void);

/* Notes the loaded structure BSP in the header, so that loading the save can bring it back first. */
void game_state_bsp_begin(void);

/* Counts revert countdowns that start less than 8 seconds of game time after the last save while both
   saves are available. */
void __fastcall game_state_count_quick_reverts(void);

#endif
