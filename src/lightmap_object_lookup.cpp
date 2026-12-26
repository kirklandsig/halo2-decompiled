// @flags /O2 /arch:SSE /Gr /Ob1
/* The search for the baked light of a scenery object, made when a part of the level is loaded. */

#include "base_definitions.h"
#include "globals.h"
#include "lightmap_object_lookup.h"

enum { _placement_source_with_origin_bsp = 0 };

struct s_scenery_location
{
	long unique_id;
	short origin_bsp;
	byte object_type;
	byte placement_source;
};

// Finds the baked light of a scenery object by its placement and the checksum of its render model, or returns NONE.
// @retail 0x10a8b0
long lightmap_find_object_entry(s_scenery_location *location, long model_checksum)
{
	long result = NONE;

	if (g_level_baked_lighting && g_level_baked_lighting->count > 0)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
		long i = 0;
		long count = lightmap->object_count;

		for (; i < count; i++)
		{
			s_bsp_location_entry *entry = &lightmap->objects[i];
			byte match = (entry->object_type == location->object_type) &
				(entry->placement_source == location->placement_source) &
				(entry->unique_id == location->unique_id);

			// The extra mask matches the original's code.
			match &= 1;
			if (match && entry->placement_source == _placement_source_with_origin_bsp)
				match &= entry->origin_bsp == location->origin_bsp;
			if (match && entry->model_checksum == model_checksum)
			{
				result = i;
				goto done;
			}
		}
	}
done:
	return result;
}
