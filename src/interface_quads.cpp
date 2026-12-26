// @flags /O1 /Oi /arch:SSE /Gr
// The interface uses screen rectangles to divide player views and textured quads to place
// bitmaps such as teammate markers around a fixed point on the screen.

#include "interface_rectangle.h"
#include "bitmap_sequences.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include <string.h>
#include "interface_quads.h"
#include "render_device.h"
#include "render_targets.h"

long g_render_split_screen_layout;
extern long g_render_player_view_count;

struct s_short_rectangle_edges
{
	short top;
	short left;
	short bottom;
	short right;
};

enum
{
	k_screen_middle_x = k_screen_width / 2,
	k_screen_middle_y = k_screen_height / 2,
	k_divider_half_width = 1
};

// Draws the black lines between player views. With three players, the second divider splits
// the bottom row in layout 1 or the right column in layout 2.
// @retail 0x13e635
void split_screen_draw_dividers(void)
{
	if (g_render_player_view_count > 1)
	{
		s_short_rectangle_edges divider;
		if (g_render_split_screen_layout == 1)
		{
			divider.top = k_screen_middle_y - k_divider_half_width;
			divider.left = 0;
			divider.bottom = k_screen_middle_y + k_divider_half_width;
			divider.right = k_screen_width;
			interface_rectangle_fill((short_rectangle2d const *)&divider, k_black_color);
			if (g_render_player_view_count > 2)
			{
				if (g_render_player_view_count == 3)
				{
					divider.top = k_screen_middle_y;
					divider.left = k_screen_middle_x - k_divider_half_width;
					divider.bottom = k_screen_height;
					divider.right = k_screen_middle_x + k_divider_half_width;
					interface_rectangle_fill((short_rectangle2d const *)&divider, k_black_color);
				}
				else
				{
					divider.top = 0;
					divider.left = k_screen_middle_x - k_divider_half_width;
					divider.bottom = k_screen_height;
					divider.right = k_screen_middle_x + k_divider_half_width;
					interface_rectangle_fill((short_rectangle2d const *)&divider, k_black_color);
				}
			}
		}
		else
		{
			divider.top = 0;
			divider.left = k_screen_middle_x - k_divider_half_width;
			divider.bottom = k_screen_height;
			divider.right = k_screen_middle_x + k_divider_half_width;
			interface_rectangle_fill((short_rectangle2d const *)&divider, k_black_color);
			if (g_render_player_view_count > 2)
			{
				if (g_render_player_view_count == 3)
				{
					divider.left = k_screen_middle_x;
					divider.top = k_screen_middle_y - k_divider_half_width;
					divider.bottom = k_screen_middle_y + k_divider_half_width;
					divider.right = k_screen_width;
					interface_rectangle_fill((short_rectangle2d const *)&divider, k_black_color);
				}
				else
				{
					divider.left = 0;
					divider.top = k_screen_middle_y - k_divider_half_width;
					divider.bottom = k_screen_middle_y + k_divider_half_width;
					divider.right = k_screen_width;
					interface_rectangle_fill((short_rectangle2d const *)&divider, k_black_color);
				}
			}
		}
	}
}

struct s_bitmap_screen_position
{
	short x;
	short y;
};

struct s_bitmap_quad_vertex
{
	point2f position;
	point2f texture;
	dword color;
};

// Place the bitmap's registration point at screen_position and rotate about it by angle in radians.
// The bounds are fractions of the original bitmap. Null bounds draw the whole bitmap.
// The alpha value ranges from 0 for transparent to 1 for opaque.
// @retail 0x13e703
void bitmap_draw_about_origin(byte const *bitmap, s_bitmap_screen_position const *screen_position,
	box2f const *bounds, real scale, real angle, real alpha)
{
	box2f full_bounds = { 0.0f, 1.0f, 0.0f, 1.0f };
	real sine = (real)sin(angle);
	real cosine = (real)cos(angle);
	if (!bounds)
		bounds = &full_bounds;
	dword vertex_color = ((dword)(alpha * 255.0f) << 24) | 0xffffff;
	s_bitmap_quad_vertex vertices[4];
	// Visit the bitmap corners clockwise from the top left before rotating them about the registration point.
	for (short corner = 0; corner < 4; corner++)
	{
		real u = ((corner + 1) & 2) ? bounds->x1 : bounds->x0;
		real v = corner > 1 ? bounds->y1 : bounds->y0;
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
	request.point_sampling = false;
	request.transform_scale_y = 1.0f;
	request.transform_scale_x = 1.0f;
	request.shader_scale_y = 1.0f;
	request.shader_scale_x = 1.0f;
	request.unsigned_blend_mode = 7;
	request.bitmaps[0] = (s_bitmap_element *)bitmap;
	interface_quad_draw(&request, vertices);
}
