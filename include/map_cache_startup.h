/* At startup the game opens six slots for maps on the hard disk. */

#ifndef MAP_CACHE_STARTUP_H
#define MAP_CACHE_STARTUP_H

/* Startup clears the slot table (0x385c bytes) and copy state (0xb40 bytes) before opening the files. */
void __fastcall cache_files_reset_and_open(void);

#endif
