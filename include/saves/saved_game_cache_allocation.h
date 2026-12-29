/* The save cache holds built-in files and the directory entries used to look up stored saves. */

#ifndef SAVED_GAME_CACHE_ALLOCATION_H
#define SAVED_GAME_CACHE_ALLOCATION_H

/* Allocates and installs an empty save cache and requests a full refresh. memory_source points to a
   c_memory_source. Allocation must succeed. The cache takes the current generation before the counter
   advances modulo 512. File indices carry this number, so those from an older cache can be told apart. */
void __fastcall saved_game_cache_allocate(void *memory_source);

#endif
