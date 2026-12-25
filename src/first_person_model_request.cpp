// @flags /O2 /Gr /arch:SSE
/* Loading what the first person view needs before it is drawn. */

#include "geometry_materials.h"
#include "bitmap_sequences.h"
#include "base_definitions.h"
#include "globals.h"
#include "target_cache_storage.h"
#include "geometry_cache.h"
#include "bitmap_texture_fetch.h"
#include "first_person_model_request.h"
#include "render_model_tag.h"

enum
{
	k_first_person_geometry_background_read = 10,
	k_first_person_bitmap_full_size_high_priority = 14
};

// Asks for the geometry of every section and for all textures of the materials of the first-person models
// that first_person_render_models_update has collected. The geometry is read in the background.
// @retail 0x3d600
void first_person_models_request_resources(void)
{
	for (long model_index = 0; model_index < g_target_cache_storage.model_count; ++model_index)
	{
		s_render_model_tag_view *definition =
			(s_render_model_tag_view *)g_tag_instances[g_target_cache_storage.models[model_index].tag & 0xffff].bytes;
		for (long section = 0; section < definition->section_count; ++section)
		{
			s_render_model_section_request *sections = definition->sections;
			geometry_cache_block_acquire(&sections[section].block, k_first_person_geometry_background_read);
		}
		for (long material = 0; material < definition->material_count; ++material)
		{
			s_material_shader_reference *entry = &definition->materials[material];
			if (entry->shader_tag_index == NONE)
				continue;
			s_material_shader_data *shader =
				((s_material_shader *)g_tag_instances[entry->shader_tag_index & 0xffff].bytes)->data;
			for (long texture = 0; texture < shader->bitmap_count; ++texture)
			{
				long const &bitmap_tag = shader->bitmaps[texture].bitmap_tag_index;
				if (bitmap_tag == NONE)
					continue;
				s_bitmap_tag *bitmap = g_tag_instances[bitmap_tag & 0xffff].group;
				for (long index = 0; index < bitmap->bitmap_count; ++index)
				{
					s_bitmap_predict_view *image = (s_bitmap_predict_view *)(bitmap->bitmaps + index);
					if (image)
						bitmap_predict_inline(image, k_first_person_bitmap_full_size_high_priority);
				}
			}
		}
	}
}
