// @flags /O2 /arch:SSE /Gr /Ob1
/* Scenery looks up its baked lighting when the object is created and whenever a structure BSP loads. */

#include "base_definitions.h"
#include "globals.h"
#include "lightmap_object_lookup.h"

enum { _placement_source_with_origin_bsp = 0 };

// Returns the first matching index in the lightmap's objects and object_runs arrays, or NONE.
// The placement identifier and render model checksum must both match.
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
			// Keep the comparison in this order and the extra mask to match the original.
			byte match = (entry->identifier.type == location->type) &
				(entry->identifier.source == location->source) &
				(entry->identifier.unique_id == location->unique_id);

			match &= 1;
			if (match && entry->identifier.source == _placement_source_with_origin_bsp)
				match &= entry->identifier.origin_bsp == location->origin_bsp;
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
