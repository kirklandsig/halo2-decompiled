/* Each map starts with two empty checkpoint slots. The game records the map and current structure in every save
   and falls back to the older checkpoint after repeated quick reverts. */

#ifndef GAME_STATE_LIFECYCLE_H
#define GAME_STATE_LIFECYCLE_H

/* Forgets the saves of the last map and fills in the header for the new one: the layout checksum, address
   and version that a save must share, the map's name and identifier, and the options of the game. */
void game_state_map_begin(void);

/* Notes the loaded section of the map (its structure BSP) in the header, so that loading the save can bring it
   back first. */
void game_state_bsp_begin(void);

/* Counts consecutive revert countdowns started less than eight game seconds after the latest save.
   The fifth selects the older checkpoint and retires the newer one. Starting later resets the count, and so
   does starting without an older checkpoint to go back to. A checkpoint counts here once its slot has been
   selected, even if the write failed. */
void __fastcall game_state_count_quick_reverts(void);

#endif
