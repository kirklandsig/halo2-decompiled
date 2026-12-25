// @flags /O2 /Gr /arch:SSE
/* Loading what the first person view needs before it is drawn. */

#include "bitmap_sequences.h"
#include "base_definitions.h"
#include "globals.h"
#include "target_cache_storage.h"
#include "geometry_cache.h"
#include "bitmap_texture_fetch.h"
#include "first_person_model_request.h"

// Asks for the geometry of every section and for all textures of the materials of the first-person models
// that first_person_render_models_update has collected. The geometry is read in the background.
// @retail 0x3d600
void first_person_models_request_resources(void)
{
	for (long cache = 0; cache < g_target_cache_storage.model_count; ++cache)
	{
		byte *definition = g_tag_instances[g_target_cache_storage.models[cache].tag & 0xffff].bytes;
		for (long section = 0; section < *(long *)(definition + 0x24); ++section)
		{
			byte *sections = *(byte **)(definition + 0x28);
			geometry_cache_block_acquire((s_geometry_block_info *)(sections + section * 0x5c + 0x38), 10);
		}
		for (long material = 0; material < *(long *)(definition + 0x60); ++material)
		{
			byte *entry = *(byte **)(definition + 0x64) + material * 0x20;
			if (*(long *)(entry + 0xc) == NONE) continue;
			byte *shader = *(byte **)(g_tag_instances[*(long *)(entry + 0xc) & 0xffff].bytes + 0x24);
			for (long texture = 0; texture < *(long *)(shader + 4); ++texture)
			{
				long const &bitmap_tag = *(long *)(*(byte **)(shader + 8) + texture * 0xc);
				if (bitmap_tag == NONE) continue;
				s_bitmap_tag *bitmap = g_tag_instances[bitmap_tag & 0xffff].group;
				for (long index = 0; index < bitmap->bitmap_count; ++index)
				{
					s_bitmap_predict_view *image = (s_bitmap_predict_view *)(bitmap->bitmaps + index);
					if (image) bitmap_predict_inline(image, 14);
				}
			}
		}
	}
}
