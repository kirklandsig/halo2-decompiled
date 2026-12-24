#include "base_definitions.h"
#include "real_math_types.h"
#include <string.h>
// @flags /O1 /Oi /arch:SSE /Gr

long g_render_split_screen_layout;
extern long g_render_player_view_count;

struct s_short_rectangle_edges
{
	short top;
	short left;
	short bottom;
	short right;
};

void interface_rectangle_fill(struct short_rectangle2d const *arg_2, dword arg_1);

// Draws the black lines between the views of two to four players on one screen.
// @retail 0x13e635
void split_screen_draw_dividers(void)
{
	if (g_render_player_view_count > 1)
	{
		s_short_rectangle_edges local_1;
		if (g_render_split_screen_layout == 1)
		{
			local_1.top = 239;
			local_1.left = 0;
			local_1.bottom = 241;
			local_1.right = 640;
			interface_rectangle_fill((short_rectangle2d const *)&local_1, 0xff000000);
			if (g_render_player_view_count > 2)
			{
				if (g_render_player_view_count == 3)
				{
					local_1.top = 240;
					local_1.left = 319;
					local_1.bottom = 480;
					local_1.right = 321;
					interface_rectangle_fill((short_rectangle2d const *)&local_1, 0xff000000);
				}
				else
				{
					local_1.top = 0;
					local_1.left = 319;
					local_1.bottom = 480;
					local_1.right = 321;
					interface_rectangle_fill((short_rectangle2d const *)&local_1, 0xff000000);
				}
			}
		}
		else
		{
			local_1.top = 0;
			local_1.left = 319;
			local_1.bottom = 480;
			local_1.right = 321;
			interface_rectangle_fill((short_rectangle2d const *)&local_1, 0xff000000);
			if (g_render_player_view_count > 2)
			{
				if (g_render_player_view_count == 3)
				{
					local_1.left = 320;
					local_1.top = 239;
					local_1.bottom = 241;
					local_1.right = 640;
					interface_rectangle_fill((short_rectangle2d const *)&local_1, 0xff000000);
				}
				else
				{
					local_1.left = 0;
					local_1.top = 239;
					local_1.bottom = 241;
					local_1.right = 640;
					interface_rectangle_fill((short_rectangle2d const *)&local_1, 0xff000000);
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

void __stdcall interface_quad_draw(void const *arg_1, void const *arg_2);

// Draws a bitmap about its own origin point, with a scale, a turn and an opacity.
// @retail 0x13e703
void bitmap_draw_about_origin(byte const *arg_1, s_bitmap_screen_position const *arg_2, box2f const *arg_3, real arg_4, real arg_5, real arg_6)
{
	box2f local_1 = { 0.0f, 1.0f, 0.0f, 1.0f };
	real local_2 = (real)sin(arg_5);
	real cosine = (real)cos(arg_5);
	if (!arg_3)
		arg_3 = &local_1;
	dword local_3 = ((dword)(arg_6 * 255.0f) << 24) | 0xffffff;
	s_bitmap_quad_vertex local_10[4];
	for (short local_11 = 0; local_11 < 4; local_11++)
	{
		real local_12 = ((local_11 + 1) & 2) ? arg_3->x1 : arg_3->x0;
		real local_13 = local_11 > 1 ? arg_3->y1 : arg_3->y0;
		real local_4 = *(short const *)(arg_1 + 4);
		real local_6 = *(short const *)(arg_1 + 0x10);
		real local_5 = *(short const *)(arg_1 + 6);
		real local_7 = *(short const *)(arg_1 + 0x12);
		real local_8 = arg_2->x;
		real local_9 = arg_2->y;
		point2f local_19;
		local_19.x = (local_4 * local_12 - local_6) * arg_4;
		local_19.y = (local_5 * local_13 - local_7) * arg_4;
		local_10[local_11].position.x = local_19.x * cosine + local_8 - local_19.y * local_2;
		local_10[local_11].position.y = local_19.y * cosine + local_19.x * local_2 + local_9;
		local_10[local_11].texture.x = local_12;
		local_10[local_11].texture.y = local_13;
		local_10[local_11].color = local_3;
	}
	s_bitmap_quad_request local_16;
	memset(&local_16, 0, sizeof(local_16));
	local_16.pixel_shader_parameters = 0;
	*((byte *)&local_16 + 0x96) = false;
	local_16.transform_scale_y = 1.0f;
	local_16.transform_scale_x = 1.0f;
	local_16.shader_scale_y = 1.0f;
	local_16.shader_scale_x = 1.0f;
	*(word *)((byte *)&local_16 + 0x94) = 7;
	local_16.first_bitmap = (byte *)arg_1;
	interface_quad_draw(&local_16, local_10);
}
