// @flags /O2 /arch:SSE /Gr
/* The interface draws solid rectangles for split-screen dividers and the black bars
   above and below a cutscene. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "camera_storage.h"
#include "globals.h"
#include "interface_rectangle.h"
#include <string.h>

void __stdcall interface_quad_draw(void const *request, void const *vertices);

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

/* All four corners use the same packed ARGB color and sample the top left of the second
   bitmap in the fill tag. Without a loaded scenario the game skips the draw. */
// @retail 0x13c050
void interface_rectangle_fill(short_rectangle2d const *bounds, dword color)
{
	if (g_scenario)
	{
		s_interface_rectangle_globals *globals = (s_interface_rectangle_globals *)g_globals_tag;
		s_interface_rectangle_globals_entry *entry = globals->entry_count ? globals->entries : NULL;
		s_interface_bitmap_tag *bitmap_tag = (s_interface_bitmap_tag *)g_tag_instances[entry->bitmap_tag_index & 0xffff].bytes;
		real left = (real)bounds->left;
		long top = bounds->top;
		/* The barrier keeps these reads in the original order. */
		_ReadWriteBarrier();
		s_interface_bitmap *bitmaps = bitmap_tag->bitmaps;
		point2f corners[4];
		corners[0].x = left;
		corners[0].y = top;
		corners[1].x = bounds->right;
		corners[1].y = top;
		corners[2].x = bounds->right;
		corners[2].y = bounds->bottom;
		corners[3].x = left;
		corners[3].y = bounds->bottom;
		s_interface_quad_vertex vertices[4];
		vertices[0].position = corners[0];
		vertices[1].position = corners[1];
		vertices[0].texture.x = 0.0f;
		vertices[0].texture.y = 0.0f;
		vertices[1].texture.x = 0.0f;
		vertices[1].texture.y = 0.0f;
		vertices[2].texture.x = 0.0f;
		vertices[2].texture.y = 0.0f;
		vertices[3].texture.x = 0.0f;
		vertices[3].texture.y = 0.0f;
		vertices[0].color = color;
		vertices[1].color = color;
		vertices[2].color = color;
		vertices[2].position = corners[2];
		vertices[3].color = color;
		vertices[3].position = corners[3];
		s_interface_quad_request request;
		memset(&request, 0, sizeof(request));
		request.bitmaps[0] = &bitmaps[1];
		request.blend_mode = 0;
		request.flags = 0;
		request.point_sampled = false;
		request.transform_scale_y = 1.0f;
		request.transform_scale_x = 1.0f;
		request.shader_scale_y = 1.0f;
		request.shader_scale_x = 1.0f;
		interface_quad_draw(&request, vertices);
	}
}
#pragma function(_ReadWriteBarrier)
