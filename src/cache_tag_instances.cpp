// @flags /O2 /arch:SSE /Gr
/* The lookup of a tag in the table of tags of the loaded map. */

#include "base_definitions.h"
#include "globals.h"
#include "map_tags_and_load_progress.h"
#include "cache_tag_instances.h"

struct s_cache_tag_instance
{
	long group_tag;
	long datum_index;
	void *address;
	long size;
};

CHECK_SIZE(s_cache_tag_instance, 0x10);
CHECK_OFFSET(s_cache_tag_instance, datum_index, 4);

// Returns the entry of a tag, or NULL if the index is out of range or belongs to another tag.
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
