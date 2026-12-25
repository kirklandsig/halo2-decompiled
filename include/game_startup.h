/* Starting the game's subsystems, once, when the program starts. */

#ifndef GAME_STARTUP_H
#define GAME_STARTUP_H

/* Use 53-bit precision, round to nearest and mask all x87 exceptions. */
enum
{
	k_game_x87_control = 0x9001f,
	k_game_x87_control_mask = 0xfffff
};

/* Reserve the game globals in the saved state before starting the subsystems. */
void __fastcall game_start_subsystems(void);

#endif
