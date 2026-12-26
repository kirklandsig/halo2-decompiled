/* At startup the game opens six slots for maps on the hard disk. */

#ifndef MAP_CACHE_STARTUP_H
#define MAP_CACHE_STARTUP_H

/* Clears the slot table and the state of the map copy and opens the files of the six slots. If the language or
   the game's build number differs from the saved preferences, first deletes every cached map and records the
   new values. */
void __fastcall cache_files_reset_and_open(void);

#endif
