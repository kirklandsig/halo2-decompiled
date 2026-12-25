// @flags /O2 /arch:SSE /Gr /Ob1
/* When a structure loads, scenery_find_lightmap_entry looks up the baked lighting for each
   eligible scenery object by its placement and the checksum of its render model. */

#include "base_definitions.h"
#include "globals.h"
#include "lightmap_object_lookup.h"

struct s_scenery_location
{
	long unique_id;
	short origin_bsp;
	byte object_type;
	byte placement_source;
};

struct s_bsp_location_entry
{
	long unique_id;
	short origin_bsp;
	byte object_type;
	byte placement_source;
	long model_checksum;
};

struct s_bsp_locations
{
	byte unknown00[0x58];
	long count;
	s_bsp_location_entry *entries;
};

// Only placement source 0 requires a matching origin BSP. The caller reads the render model
// through a field named collision_model_index and passes its checksum in value.
// The result is the first matching index or NONE.
// @retail 0x10a8b0
long lightmap_find_object_entry(s_scenery_location *location, long value)
{
	long result = NONE;

	if (g_level_baked_lighting && g_level_baked_lighting->count > 0)
	{
		s_bsp_locations *locations = g_level_baked_lighting->locations;
		long i = 0;
		long count = locations->count;

		for (; i < count; i++)
		{
			s_bsp_location_entry *entry = &locations->entries[i];
			byte match = (entry->object_type == location->object_type) & (entry->placement_source == location->placement_source) & (entry->unique_id == location->unique_id);

			// The extra mask matches the original's code.
			match &= 1;
			if (match && !entry->placement_source)
				match &= entry->origin_bsp == location->origin_bsp;
			if (match && entry->model_checksum == value)
			{
				result = i;
				goto done;
			}
		}
	}
done:
	return result;
}
