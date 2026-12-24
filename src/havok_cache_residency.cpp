// @flags /O2 /Ob1 /Gr
// Tells whether an object of Havok (third-party physics library) lies in the tag data of the loaded map. Such
// an object is never freed: when its last reference goes, the callers set the count back to 1.

#include "base_definitions.h"
#include "map_tags_and_load_progress.h"

#define PIN(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

// Returns the tag data size in bytes, or zero when no map is loaded.
PRIVATE inline long cache_file_get_loaded_size()
{
    if (cache_file_globals.loaded)
        return cache_file_globals.header.tag_memory_size;
    return 0;
}

// The address range includes both 0x80061000 and the address just past the tag data.
// With no map loaded, only the base address passes. The clamp repeats the size lookup above
// the upper bound to match the original's code.
// @retail 0x279740
bool __cdecl havok_object_is_cache_resident(long value)
{
    long bounded = value < (long)0x80061000 ? (long)0x80061000 :
        value > (long)0x80061000 + cache_file_get_loaded_size() ?
        (long)0x80061000 + cache_file_get_loaded_size() : value;
    return bounded == value;
}
