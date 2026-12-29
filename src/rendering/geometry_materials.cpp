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

/* Returns true for the two part types without a lightmap, _geometry_part_without_lightmap (4) and
   _geometry_part_not_drawn_without_lightmap (5) in s_geometry_part_range::type, and false for other
   values. Surface lighting skips the lightmap for both. When the model has vertex bounds,
   visible_geometry_set_vertex_bounds enables position decompression (flag 1) for both.
   render_model_draw_with_nodes skips _geometry_part_not_drawn_without_lightmap before this test,
   so only _geometry_part_without_lightmap passes it there. */
// @retail 0x13d9f0
bool geometry_part_skips_lightmap(long type)
{
	return !geometry_part_type_takes_lightmap(type);
}

// Returns the bitmap tag the material's shader selects for surface lighting, or NONE.
// The first pair in the shader's index table selects the bitmap.
// @retail 0x13da30
long geometry_material_get_bitmap(s_material_shader_reference const *material)
{
	long result = NONE;
	if (material && material->shader_tag_index != NONE)
	{
		s_material_shader_data *shader_data =
			((s_material_shader *)g_tag_instances[material->shader_tag_index & k_tag_index_mask].bytes)->data;
		result = *shader_data->bitmap_index_table;
		if (result != NONE)
		{
			result = shader_data->bitmaps[result].bitmap_tag_index;
		}
	}
	return result;
}
