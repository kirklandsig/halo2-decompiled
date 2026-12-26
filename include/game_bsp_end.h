/* Stops the game subsystems for the current section of the level (the structure BSP). */

#ifndef GAME_BSP_END_H
#define GAME_BSP_END_H

/* Calls each registered bsp_end in reverse startup order while the old structure is still
   current. Then sets active_bsp_index to NONE. */
void __fastcall game_bsp_end();

#endif
