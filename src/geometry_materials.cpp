// @flags /O2 /Gr
/* surface_lighting_sample_triangle uses these helpers to decide when to skip the lightmap
   and to find the material's base bitmap. */

#include "base_definitions.h"
#include "globals.h"
#include "geometry_materials.h"

/* Written this way to match the original's code. */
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

/* For types 4 and 5, surface_lighting_sample_triangle skips the lightmap and returns success.
   It writes a fixed gray only when the caller requests a value. The type is the first word
   of a 0x48-byte part. */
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
