/* Startup and shutdown of the game and the devices it uses. */

#ifndef PROGRAM_LIFECYCLE_H
#define PROGRAM_LIFECYCLE_H

/* Starts input and sound once the renderer has a device. Returns false if the launch check fails
   or no device is available. */
bool __fastcall program_initialize();

/* Closes the devices, caches and job handles and releases the static memory pool. */
void __fastcall program_dispose();

/* Reserves game memory, runs the main loop if startup succeeds and releases memory on exit. Never returns. */
void __fastcall program_run();

#endif
