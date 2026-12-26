/* Starting the game subsystems for a newly loaded structure BSP. */

#ifndef GAME_BSP_BEGIN_H
#define GAME_BSP_BEGIN_H

/* Clears the visible, locally visible and active cluster masks, makes the loaded structure
   current and calls each registered bsp_begin in startup order. */
void __fastcall game_bsp_begin();

#endif
