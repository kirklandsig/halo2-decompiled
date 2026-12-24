// @flags /O2 /Ob1 /Gr
/* SOUND_CACHE_DISPOSE.CPP: the sound cache's dispose (part of retail's
   sound_cache_request_part.cpp, with the rest in src/sound_cache.cpp). It is in a
   file of its own built /Ob1 because retail calls it from sound_system_dispose
   (0x125600) where LTCG inlines it from an /Ob2 file. */

#include "base_definitions.h"
#include "sound_cache.h"
#include "physical_memory.h"
#include "data_array.h"

// Releases the sound cache entry pool and page allocator and clears the cache memory pointer.
// @retail 0x2186b0
void sound_cache_destroy_pools(void)
{
	data_dispose(g_sound_cache_entries);
	((s_physical_object *)g_sound_cache_allocator)->allocator->deallocate(g_sound_cache_allocator);
	g_sound_cache_memory = 0;
}
