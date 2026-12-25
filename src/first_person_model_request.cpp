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
	k_geometry_cache_read_flag = 1 << 1,
	k_geometry_cache_background_read_flag = 1 << 3,
	k_first_person_geometry_background_read = k_geometry_cache_read_flag | k_geometry_cache_background_read_flag,

	k_bitmap_request_load_flag = 1 << 1,
	k_bitmap_full_size_flag = 1 << 2,
	k_bitmap_raised_priority_flag = 1 << 3,
	k_first_person_bitmap_full_size_high_priority =
		k_bitmap_request_load_flag | k_bitmap_full_size_flag | k_bitmap_raised_priority_flag
};

// Queue the models collected by first_person_render_models_update without waiting for them to load.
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

		// Each texture slot in a material can refer to a whole sequence of images.
		for (long material = 0; material < definition->material_count; ++material)
		{
			s_material_shader_reference *shader_reference = &definition->materials[material];
			if (shader_reference->shader_tag_index == NONE)
				continue;
			s_material_shader_data *shader =
				((s_material_shader *)g_tag_instances[shader_reference->shader_tag_index & 0xffff].bytes)->data;
			for (long texture_slot = 0; texture_slot < shader->bitmap_count; ++texture_slot)
			{
				long const &bitmap_tag = shader->bitmaps[texture_slot].bitmap_tag_index;
				if (bitmap_tag == NONE)
					continue;
				s_bitmap_tag *bitmap = g_tag_instances[bitmap_tag & 0xffff].group;
				for (long image_index = 0; image_index < bitmap->bitmap_count; ++image_index)
				{
					s_bitmap_predict_view *image = (s_bitmap_predict_view *)(bitmap->bitmaps + image_index);
					if (image)
						bitmap_predict_inline(image, k_first_person_bitmap_full_size_high_priority);
				}
			}
		}
	}
}
