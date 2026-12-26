// @flags /O2 /Gr
/* Helpers for geometry part types and material shader bitmaps, used by surface lighting and
   model rendering. */

#include "base_definitions.h"
#include "globals.h"
#include "geometry_materials.h"

static inline bool geometry_part_type_takes_lightmap(long type)
{
	switch (type)
	{
	case _geometry_part_lightmapped_first:
	case _geometry_part_lightmapped_second:
	case _geometry_part_lightmapped_third:
		return true;
	case _geometry_part_without_lightmap:
	case _geometry_part_not_drawn_without_lightmap:
		return false;
	}
	return true;
}

// Unrecognized part types take a lightmap by default.
// @retail 0x13d9f0
bool geometry_part_skips_lightmap(long type)
{
	return !geometry_part_type_takes_lightmap(type);
}

// The first pair in the index table selects the bitmap used for surface lighting.
// @retail 0x13da30
long geometry_material_get_bitmap(s_material_shader_reference const *material)
{
	long result = NONE;
	if (material && material->shader_tag_index != NONE)
	{
		s_material_shader_data *shader_data =
			((s_material_shader *)g_tag_instances[material->shader_tag_index & 0xffff].bytes)->data;
		result = *shader_data->bitmap_index_table;
		if (result != NONE)
		{
			result = shader_data->bitmaps[result].bitmap_tag_index;
		}
	}
	return result;
}
