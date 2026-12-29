// @flags /O2 /Ob1 /Gr
/* Releases the sound cache pools when the last user of the sound system leaves (sound_system_dispose). The chunk
   storage belongs to a stage of physical memory, which frees everything taken from it at once.
   sound_cache_destroy_pools has a file of its own so that sound_system_dispose calls it instead of having it
   inlined, to match the original's code. */

#include "base_definitions.h"
#include "sound_cache.h"
#include "physical_memory.h"
#include "data_array.h"
#include "sound_cache_dispose.h"

// Frees the cache's entries and its allocator. The memory of the chunks is only forgotten, not freed here.
// @retail 0x2186b0
void sound_cache_destroy_pools(void)
{
	data_dispose(g_sound_cache_entries);
	((s_page_cache_allocator *)g_sound_cache_allocator)->allocator->deallocate(g_sound_cache_allocator);
	g_sound_cache_memory = 0;
}
