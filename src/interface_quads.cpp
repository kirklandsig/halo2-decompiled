// @flags /O1 /Oi /arch:SSE /Gr
// The interface uses screen rectangles to divide player views and textured quads to place
// bitmaps such as teammate markers around a fixed point on the screen.

#include "interface_rectangle.h"
#include "camera_storage.h"
#include "render_frame_views.h"
#include "bitmap_pixels.h"
#include "packed_shader_alpha.h"
#include "interface_bitmap_quad.h"
#include "bitmap_sequences.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include <string.h>
#include "interface_quads.h"
#include "render_device.h"
#include "render_targets.h"
#include "render_pass_states.h"

long g_render_split_screen_layout;
extern long g_render_player_view_count;

enum
{
	k_screen_middle_x = k_screen_width / 2,
	k_screen_middle_y = k_screen_height / 2,
	k_divider_half_width = 1,
	k_vertex_alpha_shift = 24
};

// Draws the black lines between player views. With three players, the second divider splits
// the bottom row in a horizontal split or the right column in a vertical split.
// @retail 0x13e635
void split_screen_draw_dividers(void)
{
	if (g_render_player_view_count > 1)
	{
		short_rectangle2d divider;
		if (g_render_split_screen_layout == _split_screen_rows)
		{
			// A horizontal divider separates the rows across the full screen.
			divider.top = k_screen_middle_y - k_divider_half_width;
			divider.left = 0;
			divider.bottom = k_screen_middle_y + k_divider_half_width;
			divider.right = k_screen_width;
			interface_rectangle_fill(&divider, k_black_color);
			if (g_render_player_view_count > 2)
			{
				if (g_render_player_view_count == 3)
				{
					divider.top = k_screen_middle_y;
					divider.left = k_screen_middle_x - k_divider_half_width;
					divider.bottom = k_screen_height;
					divider.right = k_screen_middle_x + k_divider_half_width;
					interface_rectangle_fill(&divider, k_black_color);
				}
				else
				{
					divider.top = 0;
					divider.left = k_screen_middle_x - k_divider_half_width;
					divider.bottom = k_screen_height;
					divider.right = k_screen_middle_x + k_divider_half_width;
					interface_rectangle_fill(&divider, k_black_color);
				}
			}
		}
		else
		{
			// A vertical divider runs the full height between columns.
			divider.top = 0;
			divider.left = k_screen_middle_x - k_divider_half_width;
			divider.bottom = k_screen_height;
			divider.right = k_screen_middle_x + k_divider_half_width;
			interface_rectangle_fill(&divider, k_black_color);
			if (g_render_player_view_count > 2)
			{
				if (g_render_player_view_count == 3)
				{
					divider.left = k_screen_middle_x;
					divider.top = k_screen_middle_y - k_divider_half_width;
					divider.bottom = k_screen_middle_y + k_divider_half_width;
					divider.right = k_screen_width;
					interface_rectangle_fill(&divider, k_black_color);
				}
				else
				{
					divider.left = 0;
					divider.top = k_screen_middle_y - k_divider_half_width;
					divider.bottom = k_screen_middle_y + k_divider_half_width;
					divider.right = k_screen_width;
					interface_rectangle_fill(&divider, k_black_color);
				}
			}
		}
	}
}

// Draws a scaled and rotated bitmap. Its registration point, the pivot stored with the bitmap, lands on
// screen_position and the bitmap turns about it by angle in radians.
// The bounds are fractions of the original bitmap. Null bounds draw the whole bitmap.
// The alpha value ranges from 0 for transparent to 1 for opaque. Drawing requires a screen view.
// @retail 0x13e703
void bitmap_draw_about_origin(byte const *bitmap, short_point2d const *screen_position,
	box2f const *bounds, real scale, real angle, real alpha)
{
	box2f full_bounds = { 0.0f, 1.0f, 0.0f, 1.0f };
	real sine = (real)sin(angle);
	real cosine = (real)cos(angle);
	if (!bounds)
		bounds = &full_bounds;
	// The three color bytes stay white. Only the high byte sets opacity.
	dword vertex_color = ((dword)(alpha * k_shader_alpha_scale) << k_vertex_alpha_shift) | k_pixel32_rgb_mask;
	s_interface_quad_vertex vertices[k_quad_corner_count];
	// Visit the bitmap corners clockwise from the top left before rotating them about the registration point.
	// Bit 1 of corner + 1 selects the right edge for corners 1 and 2. Corners 2 and 3 use the bottom edge.
	for (short corner = 0; corner < (int)k_quad_corner_count; corner++)
	{
		real u = ((corner + 1) & 2) ? bounds->x1 : bounds->x0;
		real v = corner > 1 ? bounds->y1 : bounds->y0;
		// The caller passes the bitmap element as bytes.
		real width = ((s_bitmap_element const *)bitmap)->width;
		real registration_x = ((s_bitmap_element const *)bitmap)->registration_point[0];
		real height = ((s_bitmap_element const *)bitmap)->height;
		real registration_y = ((s_bitmap_element const *)bitmap)->registration_point[1];
		real screen_x = screen_position->x;
		real screen_y = screen_position->y;
		point2f offset;
		offset.x = (width * u - registration_x) * scale;
		offset.y = (height * v - registration_y) * scale;
		vertices[corner].position.x = offset.x * cosine + screen_x - offset.y * sine;
		vertices[corner].position.y = offset.y * cosine + offset.x * sine + screen_y;
		vertices[corner].texture.x = u;
		vertices[corner].texture.y = v;
		vertices[corner].color = vertex_color;
	}
	s_interface_quad_request request;
	memset(&request, 0, sizeof(request));
	// Draw one bitmap with linear filtering and premultiplied alpha blending.
	request.flags = 0;
	request.point_sampled = false;
	request.transform_scale_y = 1.0f;
	request.transform_scale_x = 1.0f;
	request.shader_scale_y = 1.0f;
	request.shader_scale_x = 1.0f;
	request.unsigned_blend_mode = _blend_mode_premultiplied_alpha;
	request.bitmaps[0] = (s_bitmap_element *)bitmap;
	interface_quad_draw(&request, vertices);
}
