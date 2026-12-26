/* The save cache holds built-in files and the directory entries used to look up stored saves. */

#ifndef SAVED_GAME_CACHE_ALLOCATION_H
#define SAVED_GAME_CACHE_ALLOCATION_H

/* The cache takes the current generation before the counter advances. It wraps after 512 generations. */
void __fastcall saved_game_cache_allocate(void *memory_source);

#endif
