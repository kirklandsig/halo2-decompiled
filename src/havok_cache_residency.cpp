// @flags /O2 /Ob1 /Gr
#include "base_definitions.h"
#include "map_tags_and_load_progress.h"


#define PIN(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

PRIVATE inline long cache_file_get_loaded_size()
{
    if (cache_file_globals.loaded)
        return cache_file_globals.header.tag_memory_size;
    return 0;
}

// Checks whether a pointer lies between the cache base and the end of the loaded tag region, inclusive.
// @retail 0x279740
bool __cdecl havok_object_is_cache_resident(long value)
{
    long bounded = value < (long)0x80061000 ? (long)0x80061000 :
        value > (long)0x80061000 + cache_file_get_loaded_size() ?
        (long)0x80061000 + cache_file_get_loaded_size() : value;
    return bounded == value;
}
