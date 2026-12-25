/* The main loop starts the game subsystems once and runs frames until exit. */

#ifndef MAIN_RUN_AND_SHUT_DOWN_H
#define MAIN_RUN_AND_SHUT_DOWN_H

/* The first loading screen can play the intro before the main menu gets the request. The loop checks exit
   request 1 between frames. */
void __fastcall main_loop_run_until_exit(void);

#endif
