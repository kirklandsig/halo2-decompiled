// @flags /O2 /Ob1 /Gr
// Tells whether an object of Havok (third-party physics library) lies in the tag data of the loaded map. Such
// an object is never freed: when its last reference goes, the callers set the count back to 1.

#include "base_definitions.h"
#include "map_tags_and_load_progress.h"

#define k_cache_tag_memory_base_address 0x80061000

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
bool __cdecl havok_object_is_cache_resident(long address)
{
	long bounded = address < (long)k_cache_tag_memory_base_address ? (long)k_cache_tag_memory_base_address :
		address > (long)k_cache_tag_memory_base_address + cache_file_get_loaded_size() ?
		(long)k_cache_tag_memory_base_address + cache_file_get_loaded_size() : address;
	return bounded == address;
}
