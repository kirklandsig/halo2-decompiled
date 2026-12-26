/* The main loop starts the game subsystems once and runs frames until exit. */

#ifndef MAIN_RUN_AND_SHUT_DOWN_H
#define MAIN_RUN_AND_SHUT_DOWN_H

/* Offers the intro to the first loading screen or the menu. Checks for a quit request between frames, then
   unloads the map and shuts down the subsystems in reverse order. */
void __fastcall main_loop_run_until_exit(void);

#endif
