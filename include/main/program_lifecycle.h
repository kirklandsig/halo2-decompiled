/* Startup and shutdown of the game and the devices it uses. */

#ifndef PROGRAM_LIFECYCLE_H
#define PROGRAM_LIFECYCLE_H

/* Sets up the game's memory, job queue, preferences, fonts, caches and devices and returns true
   if a render device is available. Without one, returns false before starting input and sound.
   With one, it calls both initializers without checking whether they succeed.
   The demo launch check always succeeds. */
bool __fastcall program_initialize();

/* Closes the devices, caches and job handles and releases the static memory pool. */
void __fastcall program_dispose();

/* Reserves physical memory, starts the game, runs the main loop and shuts down through program_dispose.
   If startup fails, skips the main loop and program_dispose but still releases the physical memory.
   Never returns. */
void __fastcall program_run();

#endif
