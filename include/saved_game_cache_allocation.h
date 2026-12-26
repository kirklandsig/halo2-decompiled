/* The save cache holds built-in files and the directory entries used to look up stored saves. */

#ifndef SAVED_GAME_CACHE_ALLOCATION_H
#define SAVED_GAME_CACHE_ALLOCATION_H

/* Allocates an empty cache from the supplied memory source and requests a full refresh. The cache takes the
   current generation before the counter advances modulo 512. */
void __fastcall saved_game_cache_allocate(void *memory_source);

#endif
