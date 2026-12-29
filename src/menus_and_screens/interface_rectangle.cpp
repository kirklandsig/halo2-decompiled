// @flags /O2 /arch:SSE /Gr
/* The interface draws solid rectangles for split-screen dividers and the black bars
   above and below a cutscene. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "camera_storage.h"
#include "globals.h"
#include "interface_rectangle.h"
#include "render_globals_definition.h"
#include <string.h>
#include "render_device.h"
#include "interface_bitmap_quad.h"
#include "render_pass_states.h"

enum
{
	k_interface_fill_bitmap = 1
};

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

/* Fills a screen rectangle with the supplied packed ARGB color. Drawing requires a screen view
   and a loaded scenario. Without blend constants, interface_quad_draw sets up its pixel shader only if
   the first bitmap is present. The fill uses the second image of the render globals' default bitmap tag.
   All four corners sample its top left, so the color is the same everywhere. */
// @retail 0x13c050
void interface_rectangle_fill(short_rectangle2d const *bounds, dword color)
{
	if (g_scenario)
	{
		s_tag_header_globals *globals = g_globals_tag;
		s_render_globals_definition *entry = globals->render_globals_count ?
			(s_render_globals_definition *)globals->render_settings : NULL;
		s_bitmap_tag *bitmap_tag = g_tag_instances[entry->default_bitmap.tag_index & k_tag_index_mask].bitmap;
		real left = (real)bounds->left;
		long top = bounds->top;
		/* The barrier keeps these reads in the original order. */
		_ReadWriteBarrier();
		s_bitmap_element *bitmaps = bitmap_tag->bitmaps;

		point2f corners[k_quad_corner_count];
		corners[_quad_top_left].x = left;
		corners[_quad_top_left].y = top;
		corners[_quad_top_right].x = bounds->right;
		corners[_quad_top_right].y = top;
		corners[_quad_bottom_right].x = bounds->right;
		corners[_quad_bottom_right].y = bounds->bottom;
		corners[_quad_bottom_left].x = left;
		corners[_quad_bottom_left].y = bounds->bottom;

		s_interface_quad_vertex vertices[k_quad_corner_count];
		vertices[_quad_top_left].position = corners[_quad_top_left];
		vertices[_quad_top_right].position = corners[_quad_top_right];
		vertices[_quad_top_left].texture.x = 0.0f;
		vertices[_quad_top_left].texture.y = 0.0f;
		vertices[_quad_top_right].texture.x = 0.0f;
		vertices[_quad_top_right].texture.y = 0.0f;
		vertices[_quad_bottom_right].texture.x = 0.0f;
		vertices[_quad_bottom_right].texture.y = 0.0f;
		vertices[_quad_bottom_left].texture.x = 0.0f;
		vertices[_quad_bottom_left].texture.y = 0.0f;
		vertices[_quad_top_left].color = color;
		vertices[_quad_top_right].color = color;
		vertices[_quad_bottom_right].color = color;
		vertices[_quad_bottom_right].position = corners[_quad_bottom_right];
		vertices[_quad_bottom_left].color = color;
		vertices[_quad_bottom_left].position = corners[_quad_bottom_left];

		s_interface_quad_request request;
		memset(&request, 0, sizeof(request));
		request.bitmaps[0] = &bitmaps[k_interface_fill_bitmap];
		request.blend_mode = _blend_mode_alpha;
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
