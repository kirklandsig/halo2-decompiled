// @flags /O2 /Gr /arch:SSE
/* Loading what the first person view needs before it is drawn. */

#include "geometry_materials.h"
#include "bitmap_sequences.h"
#include "base_definitions.h"
#include "globals.h"
#include "first_person_render_models.h"
#include "geometry_cache.h"
#include "bitmap_texture_fetch.h"
#include "first_person_model_request.h"
#include "render_model_tag.h"
#include "structure_geometry.h"

enum
{
	k_first_person_geometry_raised_priority_read = k_geometry_block_read_flag | k_geometry_block_raised_priority_flag,

	k_first_person_bitmap_full_size_high_priority =
		k_bitmap_fetch_load_flag | k_bitmap_fetch_full_size_flag | k_bitmap_fetch_raised_priority_flag
};

// Requests the geometry and material textures of the models collected by first_person_render_models_update.
// The requests do not ask to wait for the reads. On the last frame held back for the geometry cache,
// geometry_cache_block_acquire can still block until a required geometry read is done.
// @retail 0x3d600
void first_person_models_request_resources(void)
{
	for (long model_index = 0; model_index < g_first_person_render_models.model_count; ++model_index)
	{
		s_render_model_tag_view *definition =
			(s_render_model_tag_view *)g_tag_instances[
				g_first_person_render_models.models[model_index].render_model_index & k_tag_index_mask].bytes;

		for (long section = 0; section < definition->section_count; ++section)
		{
			s_model_section_record *sections = definition->sections;
			geometry_cache_block_acquire(&sections[section].block, k_first_person_geometry_raised_priority_read);
		}

		// Request every image in each bitmap tag, regardless of how the tag groups them into sequences.
		for (long material = 0; material < definition->material_count; ++material)
		{
			s_material_shader_reference *shader_reference = &definition->materials[material];
			if (shader_reference->shader_tag_index == NONE)
				continue;
			s_material_shader_data *shader =
				((s_material_shader *)g_tag_instances[shader_reference->shader_tag_index & k_tag_index_mask].bytes)->data;
			for (long texture_slot = 0; texture_slot < shader->bitmap_count; ++texture_slot)
			{
				long const &bitmap_tag = shader->bitmaps[texture_slot].bitmap_tag_index;
				if (bitmap_tag == NONE)
					continue;
				s_bitmap_tag *bitmap = g_tag_instances[bitmap_tag & k_tag_index_mask].bitmap;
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
