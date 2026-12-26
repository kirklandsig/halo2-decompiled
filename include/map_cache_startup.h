/* At startup the game opens six slots for maps on the hard disk. */

#ifndef MAP_CACHE_STARTUP_H
#define MAP_CACHE_STARTUP_H

/* Clears the table of the slots and the state of the copy, notes the language and the build in the preferences,
   and opens the files of the slots. */
void __fastcall cache_files_reset_and_open(void);

#endif
