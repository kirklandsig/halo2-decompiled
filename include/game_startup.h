/* Starting the game's subsystems, once, when the program starts. */

#ifndef GAME_STARTUP_H
#define GAME_STARTUP_H

/* Takes the 0x1200 bytes of the game globals from the game state, so that they are part of every save, and
   calls the startup function of every subsystem in the order of the table. */
void __fastcall game_start_subsystems(void);

#endif
