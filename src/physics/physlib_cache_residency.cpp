// @flags /O2 /Ob1 /Gr
// Tests the address range the physics library treats as tag memory.
// Callers restore the last reference to objects in that range instead of freeing them.

#include "base_definitions.h"
#include "map_tags_and_load_progress.h"

// Returns the size of the reserved tag memory in bytes, or zero when no map is loaded.
PRIVATE inline long cache_file_get_loaded_size()
{
	if (cache_file_globals.loaded)
		return cache_file_globals.header.tag_memory_size;
	return 0;
}

// Returns true if the address falls in the range treated as part of the map's tag memory.
// The range includes both 0x80061000 and the address just past the tag data.
// With no map loaded, only the base address passes. The clamp repeats the size lookup above
// the upper bound to match the original's code.
// @retail 0x279740
bool __cdecl physlib_object_is_cache_resident(long address)
{
	long bounded = address < (long)k_cache_tag_memory_base_address ? (long)k_cache_tag_memory_base_address :
		address > (long)k_cache_tag_memory_base_address + cache_file_get_loaded_size() ?
		(long)k_cache_tag_memory_base_address + cache_file_get_loaded_size() : address;
	return bounded == address;
}
