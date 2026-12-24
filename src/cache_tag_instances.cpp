// @flags /O2 /arch:SSE /Gr
/* CACHE_TAG_INSTANCES.CPP: a tag's instance in the loaded cache file. Retail
   inlines it into every caller (map_tags_and_load_progress.cpp's cache_tag_get_in_group,
   cache_tag_get_in_group), so it has no address of its own; it lives in its own file so that LTCG inlines it
   after it is compiled, as retail does. */

#include "base_definitions.h"
#include "globals.h"
#include "map_tags_and_load_progress.h"

struct s_cache_tag_instance
{
	long group_tag;
	long datum_index;
	void *address;
	long size;
};

struct s_cache_tags_header_view
{
	byte unknown00[0x18];
	long instance_count;
};

s_cache_tag_instance *cache_tag_instance_get(long tag_index)
{
	s_cache_tag_instance *result = NULL;

	long index = (short)tag_index;

	if (index >= 0 && index < cache_file_globals.tags->instance_count)
	{
		s_cache_tag_instance *instance = &((s_cache_tag_instance *)g_tag_instances)[index];

		if (tag_index == instance->datum_index)
			result = instance;
	}
	return result;
}
