/* Starting the game subsystems for a newly loaded structure BSP. */

#ifndef GAME_BSP_BEGIN_H
#define GAME_BSP_BEGIN_H

/* Clears the three cluster masks of the game options (visible, locally visible and active), notes the
   loaded structure bsp as the current one and calls the bsp_begin function of every subsystem, first to
   last. */
void __fastcall game_bsp_begin();

#endif
