/* Stopping the game subsystems for the current structure BSP. */

#ifndef GAME_BSP_END_H
#define GAME_BSP_END_H

/* Calls the bsp_end function of every subsystem, last to first, so that they end in the opposite order of
   their start. Then the game has no current structure bsp. */
void __fastcall game_bsp_end();

#endif
