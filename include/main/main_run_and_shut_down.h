/* The main loop starts the game subsystems once and runs frames until exit. */

#ifndef MAIN_RUN_AND_SHUT_DOWN_H
#define MAIN_RUN_AND_SHUT_DOWN_H

/* Starts the game subsystems and runs frames until the program receives an exit request.
   The loop checks for exit between frames. Quitting to the menu leaves it running.
   On exit, it unloads the map and shuts down the subsystems in reverse startup order.
   The first loading screen or the menu can play the opening movie. */
void __fastcall main_loop_run_until_exit(void);

#endif
