/* The last user of the sound system releases the sound cache pools on shutdown. */

#ifndef SOUND_CACHE_DISPOSE_H
#define SOUND_CACHE_DISPOSE_H

/* Frees the cache's entries and its allocator. The memory of the chunks is only forgotten, not freed here. */
void __fastcall sound_cache_destroy_pools(void);

#endif
