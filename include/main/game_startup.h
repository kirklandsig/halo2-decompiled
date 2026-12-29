/* Starting the game's subsystems, once, when the program starts. */

#ifndef GAME_STARTUP_H
#define GAME_STARTUP_H

/* Use 53-bit precision, round to nearest and mask all x87 exceptions. */
enum
{
	k_game_x87_control = 0x9001f,
	k_game_x87_control_mask = 0xfffff
};

/* Starts the game's subsystems in table order. First allocates the saved state, reserves the game globals
   in it and sets the x87 floating-point control word. */
void __fastcall game_start_subsystems(void);

#endif
