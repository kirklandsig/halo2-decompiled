// @flags /O2 /Gr
/* Which geometry parts have no lightmap, and which bitmap a geometry material uses. The sampling of surface
   lighting (surface_lighting_sample_triangle) reads both. */

#include "base_definitions.h"
#include "globals.h"
#include "geometry_materials.h"

/* False only for the part types 4 and 5. Written this way to match the original's code. */
static inline bool geometry_part_type_is_not_4_or_5(long type)
{
	switch (type)
	{
	case 1:
	case 2:
	case 3:
		return true;
	case 4:
	case 5:
		return false;
	}
	return true;
}

/* Tells whether a geometry part is of type 4 or 5. Lighting samples of such a part give a fixed gray instead
   of its lightmap. The type is the first word of a 0x48-byte part. */
// @retail 0x13d9f0
bool geometry_part_skips_lightmap(long type)
{
	return !geometry_part_type_is_not_4_or_5(type);
}

/* Finds the bitmap tag that the first bitmap index of the material's shader picks, or NONE. */
// @retail 0x13da30
long geometry_material_get_bitmap(s_material_shader_reference const *material)
{
	long result = NONE;
	if (material && material->shader_tag_index != NONE)
	{
		s_material_shader_data *data = ((s_material_shader *)g_tag_instances[material->shader_tag_index & 0xffff].bytes)->data;
		result = *data->bitmap_index_table;
		if (result != NONE)
		{
			result = data->bitmaps[result].bitmap_tag_index;
		}
	}
	return result;
}
