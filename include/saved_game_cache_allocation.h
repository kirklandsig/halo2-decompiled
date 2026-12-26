/* The save cache holds built-in files and the directory entries used to look up stored saves. */

#ifndef SAVED_GAME_CACHE_ALLOCATION_H
#define SAVED_GAME_CACHE_ALLOCATION_H

/* memory_source points to a c_memory_source. Allocation must succeed. The empty cache takes the
   current generation before the counter advances modulo 512. Requests a full refresh. */
void __fastcall saved_game_cache_allocate(void *memory_source);

#endif
