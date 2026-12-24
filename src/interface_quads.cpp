// @flags /O1 /Oi /arch:SSE /Gr
// The interface uses screen rectangles to divide player views and textured quads to place
// bitmaps such as teammate markers around a fixed point on the screen.

#include "base_definitions.h"
#include "real_math_types.h"
#include <string.h>

long g_render_split_screen_layout;
extern long g_render_player_view_count;

struct s_short_rectangle_edges
{
	short top;
	short left;
	short bottom;
	short right;
};

void interface_rectangle_fill(struct short_rectangle2d const *bounds, dword color);

// Black dividers are two pixels wide on a 640 by 480 screen. With three players, only the
// bottom half of layout 1 or the right half of the other layout gets a second divider.
// @retail 0x13e635
void split_screen_draw_dividers(void)
{
	if (g_render_player_view_count > 1)
	{
		s_short_rectangle_edges divider;
		if (g_render_split_screen_layout == 1)
		{
			divider.top = 239;
			divider.left = 0;
			divider.bottom = 241;
			divider.right = 640;
			interface_rectangle_fill((short_rectangle2d const *)&divider, 0xff000000);
			if (g_render_player_view_count > 2)
			{
				if (g_render_player_view_count == 3)
				{
					divider.top = 240;
					divider.left = 319;
					divider.bottom = 480;
					divider.right = 321;
					interface_rectangle_fill((short_rectangle2d const *)&divider, 0xff000000);
				}
				else
				{
					divider.top = 0;
					divider.left = 319;
					divider.bottom = 480;
					divider.right = 321;
					interface_rectangle_fill((short_rectangle2d const *)&divider, 0xff000000);
				}
			}
		}
		else
		{
			divider.top = 0;
			divider.left = 319;
			divider.bottom = 480;
			divider.right = 321;
			interface_rectangle_fill((short_rectangle2d const *)&divider, 0xff000000);
			if (g_render_player_view_count > 2)
			{
				if (g_render_player_view_count == 3)
				{
					divider.left = 320;
					divider.top = 239;
					divider.bottom = 241;
					divider.right = 640;
					interface_rectangle_fill((short_rectangle2d const *)&divider, 0xff000000);
				}
				else
				{
					divider.left = 0;
					divider.top = 239;
					divider.bottom = 241;
					divider.right = 640;
					interface_rectangle_fill((short_rectangle2d const *)&divider, 0xff000000);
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

struct s_bitmap_quad_request
{
	dword pixel_shader_parameters;
	byte field_4[8];
	byte *first_bitmap;
	byte field_10[0x18];
	real shader_scale_x;
	real shader_scale_y;
	byte field_30[0x10];
	real transform_scale_x;
	real transform_scale_y;
	byte field_48[0x48];
	__int64 field_90;
};

void __stdcall interface_quad_draw(void const *request, void const *vertices);

// Place the bitmap's registration point at screen_position and rotate about it by angle in radians.
// The bounds are fractions of the original bitmap. Null bounds draw the whole bitmap.
// The alpha value ranges from 0 for transparent to 1 for opaque.
// @retail 0x13e703
void bitmap_draw_about_origin(byte const *bitmap, s_bitmap_screen_position const *screen_position, box2f const *bounds, real scale, real angle, real alpha)
{
	box2f full_bounds = { 0.0f, 1.0f, 0.0f, 1.0f };
	real sine = (real)sin(angle);
	real cosine = (real)cos(angle);
	if (!bounds)
		bounds = &full_bounds;
	dword vertex_color = ((dword)(alpha * 255.0f) << 24) | 0xffffff;
	s_bitmap_quad_vertex vertices[4];
	for (short corner = 0; corner < 4; corner++)
	{
		real u = ((corner + 1) & 2) ? bounds->x1 : bounds->x0;
		real v = corner > 1 ? bounds->y1 : bounds->y0;
		real width = *(short const *)(bitmap + 4);
		real registration_x = *(short const *)(bitmap + 0x10);
		real height = *(short const *)(bitmap + 6);
		real registration_y = *(short const *)(bitmap + 0x12);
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
	s_bitmap_quad_request request;
	memset(&request, 0, sizeof(request));
	// The request stores the blend mode at offset 0x94 and the point sampling flag at 0x96.
	request.pixel_shader_parameters = 0;
	*((byte *)&request + 0x96) = false;
	request.transform_scale_y = 1.0f;
	request.transform_scale_x = 1.0f;
	request.shader_scale_y = 1.0f;
	request.shader_scale_x = 1.0f;
	*(word *)((byte *)&request + 0x94) = 7;
	request.first_bitmap = (byte *)bitmap;
	interface_quad_draw(&request, vertices);
}
