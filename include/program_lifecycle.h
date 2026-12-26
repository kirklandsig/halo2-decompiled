/* Startup and shutdown of the game and the devices it uses. */

#ifndef PROGRAM_LIFECYCLE_H
#define PROGRAM_LIFECYCLE_H

/* Sets up the game's memory, job queue, preferences, fonts, caches and devices. Returns true once input and
   sound have started. If no render device is available, returns false before starting those two.
   The demo launch check always succeeds. */
bool __fastcall program_initialize();

/* Closes the devices, caches and job handles and releases the static memory pool. */
void __fastcall program_dispose();

/* Reserves physical memory. If startup succeeds, runs the main loop and calls program_dispose.
   Releases the physical memory even if startup fails. Never returns. */
void __fastcall program_run();

#endif
