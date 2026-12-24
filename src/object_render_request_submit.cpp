// @flags /O2 /arch:SSE /Gr
/* Hands the models of an object that are ready to draw to the visible geometry list, one entry per region. */
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <string.h>

struct s_object_render_request
{
	long field_0;
	long matrix_set_indices[4];
	byte field_14[4];
	long region_count[4];
	byte field_28[4];
	byte node_transform_count[4];
	byte field_30[0x18];
	byte *model_caches[4];
	byte field_58[4];
	long render_model_indices[4];
	byte field_6c[4];
	byte is_first_person_foreground[4];
	byte field_74;
	byte region_geometry_choices[4][16];
	byte field_b5[0xc6 - 0xb5];
	word region_sort_bias[4][16];
	byte field_146[0x166 - 0x146];
	short model_count;
	byte field_168[2];
	short scenery_lightmap_index;
	bool uses_first_person_models;
	byte field_16d[3];
	dword batch_flags;
	byte field_174[0x194 - 0x174];
	point3f bounds_center;
	real bounds_radius;
	byte field_1a4[8];
	dword geometry_flags;
	dword part_visibility_flags;
	real projected_diameter;
	byte field_1b8[4];
	byte distance_opacity;
	byte field_1bd;
	short cluster_mask_index;
	long depth_group_index;
	long depth_group_type;
	byte field_1c8[4];
	bool has_depth_group;
	byte field_1cd[3];
	long override_material_index;
	bool is_camouflage_pass;
	byte field_1d5[3];
	real camouflage_strength;
	real overlay_opacity;
	real group_depth;
};

typedef char t_object_render_request_size_check[sizeof(s_object_render_request) == 0x1e4 ? 1 : -1];

short visible_geometry_add(long geometry_index, dword flags,
	long render_model_index, dword matrix_set_index, long node_count, short instance_index, long region_index, byte *model_cache, short cluster_mask_index, byte distance_opacity,
	void *instance, long override_material_index, real projected_diameter, long depth_group_index, long depth_group_type,
	bool is_unbounded, bool has_empty_bounds, bool is_camouflage_pass, real camouflage_strength, real overlay_opacity,
	real group_depth, word sort_bias, point3f const *bounds_center, real bounds_radius);

// Adds the section chosen for each region of the prepared models of an object to the visible geometry list.
// With first_object_only it leaves out models that belong to another object than the first model does. A
// weapon whose definition has a nonzero short at 0x290 is drawn without a group of type 1: it is submitted
// from a copy of the request that has no depth group, no replacement material and no camouflage.
// @retail 0x133f70
void object_render_request_submit(s_object_render_request const *record, bool first_object_only)
{
	s_object_render_request const *const original = record;
	s_object_render_request copy;
	for (long i = 0; i < record->model_count; i++)
	{
		record = original;
		if (i <= 0 || !first_object_only || *(long *)original->model_caches[i] == *(long *)original->model_caches[0])
		{
			if (record->depth_group_type == 1)
			{
				byte const *definition = *(byte **)(g_object_headers->data + (*(long *)original->model_caches[i] & 0xffff) * 12 + 8);
				if (definition[0xaa] == 2 ? (bool)*(short *)(g_tag_instances[*(long *)definition & 0xffff].bytes + 0x290) : false)
				{
					memcpy(&copy, original, sizeof(copy));
					copy.has_depth_group = false;
					copy.depth_group_index = 0x1f;
					copy.depth_group_type = NONE;
					copy.override_material_index = NONE;
					copy.is_camouflage_pass = false;
					copy.camouflage_strength = 0.0f;
					record = &copy;
				}
			}
			dword flags = ((record->batch_flags & 4) << 13) | ((record->batch_flags & 0x40) << 7)
				| (record->is_first_person_foreground[i] ? 0x800 : 0) | (record->uses_first_person_models ? 0x400 : 0)
				| record->geometry_flags | record->part_visibility_flags;
			for (long j = 0; j < record->region_count[i]; j++)
			{
				byte selected = record->region_geometry_choices[i][j];
				long index;
				if (selected != 0xff)
					index = selected;
				else
					index = NONE;
				dword entry_flags = record->batch_flags;
				bool first = false;
				bool second = false;
				if (entry_flags & 2)
				{
					first = (bool)((entry_flags >> 3) & 1);
					second = (bool)((entry_flags >> 4) & 1);
				}
				visible_geometry_add(index, flags,
					record->render_model_indices[i], record->matrix_set_indices[i], record->node_transform_count[i], record->scenery_lightmap_index, j, record->model_caches[i],
					record->cluster_mask_index, record->distance_opacity, NULL, record->override_material_index, record->projected_diameter,
					record->depth_group_index, record->depth_group_type, first, second, record->is_camouflage_pass,
					record->camouflage_strength, record->overlay_opacity, record->group_depth,
					record->region_sort_bias[i][j], &record->bounds_center, record->bounds_radius);
			}
		}
	}
}
