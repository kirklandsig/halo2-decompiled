// @flags /O1 /arch:SSE /Gr
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <string.h>
#include <stddef.h>

struct s_widget_quad;
struct s_float_rect;
struct s_new_hud_bitmap_widget;
struct s_widget_transform_block;
struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;
/* the interface draw inputs: the color at 0x30 and the three colors after it */
struct s_shader_player_values
{
	byte field_0[0x30];
	color4f color;
	color3f primary_bitmap_color, secondary_bitmap_color, tertiary_bitmap_color;
	byte field_64[0xc];
};
extern s_shader_player_values g_interface_draw_inputs;
typedef char check_22aff1_color_offset[offsetof(s_shader_player_values, color) == 0x30 ? 1 : -1];
typedef char check_22aff1_last_color_offset[offsetof(s_shader_player_values, tertiary_bitmap_color) == 0x58 ? 1 : -1];
long new_hud_get_layout_size(long);
void new_hud_get_widget_bitmap(long, s_new_hud_bitmap_widget const *, long *, long *, long *, box2f *);
void new_hud_get_anchor_position(long, point2f *);
void new_hud_apply_widget_transform(s_widget_transform_block const *, point2f *, point2f *, point2f *);
double __stdcall real_ceiling(real);
double __cdecl real_floor(real);
void interface_render_textured_widget(s_widget_quad const *, s_float_rect const *, long, long, long);
color3f *unpack_color3f(dword, color3f *);
bool new_hud_is_alternate_style(long);
void new_hud_set_colored_player(long);
inline void point2f_set(point2f *point, real x, real y);

PRIVATE __forceinline real new_hud_clamp_shield_fraction(real arg_0)
{
	return arg_0 < 0.0f ? 0.0f : arg_0 > 1.0f ? 1.0f : arg_0;
}

struct s_new_hud_bitmap_geometry
{
    point2f field_0;
    real field_8;
    point2f field_c[4];
    union
    {
        struct { byte field_2c[4]; point2f field_30; };
        color3f field_2c_1;
    };
    union { long field_38; real field_38_1; };
    point2f field_3c;
    long field_44;
    point2f field_48;
    union { long field_50; real field_50_1; dword const *field_50_2; };
    box2f field_54;
    byte field_64[3];
    bool field_67;
};

PRIVATE __forceinline real real_clamp_unit_interval(real arg_0)
{
    real local_0 = arg_0;
    if (0.0f > arg_0)
        local_0 = 0.0f;
    else if (arg_0 > 1.0f)
        local_0 = 1.0f;
    return local_0;
}

#pragma intrinsic(memcpy)
// Draws a transformed HUD bitmap with optional mirroring, player colors, shield layers or zone indicators.
// @retail 0x22aff1
void new_hud_draw_bitmap_widget(long arg_0, byte const *arg_1, byte const *arg_2, real const *arg_3)
{
	long local_0 = new_hud_get_layout_size(*(word const *)(arg_2 + 0x1c));
	if (*(long const *)(arg_2 + 0x2c) != NONE && *(long const *)(arg_2 + 0x24) != NONE)
	{
		point2f horizontal_axis;
		point2f vertices[4];
		point2f vertical_axis;
		long height;
		point2f anchor;
		long bitmap_index;
		point2f origin;
		long width;
		box2f coordinates;
		bool drawn;
		new_hud_get_widget_bitmap(arg_0, (s_new_hud_bitmap_widget const *)arg_2,
			&bitmap_index, &width, &height, &coordinates);
		if (bitmap_index != NONE)
		{
			drawn = false;
			new_hud_get_anchor_position(*(word const *)(arg_2 + 0x1c), &origin);
			point2f_set(&horizontal_axis, 1.0f, 0.0f);
			point2f_set(&vertical_axis, 0.0f, 1.0f);
			switch (local_0)
			{
			case 0:
				origin.x += *(short const *)(arg_2 + 0x34);
				origin.y += *(short const *)(arg_2 + 0x36);
				anchor.x = coordinates.x0 + (coordinates.x1 - coordinates.x0) * *(real const *)(arg_2 + 0x40);
				anchor.y = coordinates.y0 + (coordinates.y1 - coordinates.y0) * *(real const *)(arg_2 + 0x44);
				break;
			case 1:
				origin.x += *(short const *)(arg_2 + 0x38);
				origin.y += *(short const *)(arg_2 + 0x3a);
				anchor.x = coordinates.x0 + (coordinates.x1 - coordinates.x0) * *(real const *)(arg_2 + 0x48);
				anchor.y = coordinates.y0 + (coordinates.y1 - coordinates.y0) * *(real const *)(arg_2 + 0x4c);
				break;
			case 2:
				origin.x += *(short const *)(arg_2 + 0x3c);
				origin.y += *(short const *)(arg_2 + 0x3e);
				anchor.x = coordinates.x0 + (coordinates.x1 - coordinates.x0) * *(real const *)(arg_2 + 0x50);
				anchor.y = coordinates.y0 + (coordinates.y1 - coordinates.y0) * *(real const *)(arg_2 + 0x54);
				break;
			}
			g_interface_draw_inputs.color = *(color4f const *)arg_3;
			new_hud_apply_widget_transform((s_widget_transform_block const *)(arg_2 + 0x58), &origin, &horizontal_axis, &vertical_axis);
			real vertical_scale = (real)height;
			long local_13 = 0;
			real horizontal_scale = (real)width;
			for (; local_13 < 4; ++local_13)
			{
				bool local_14 = local_13 > 1;
				bool local_15 = local_13 == 1 || local_13 == 2;
				real offset_y;
				real offset_x;
				offset_y = local_14 ? (real)real_ceiling((coordinates.y1 - anchor.y) * vertical_scale) :
					(real)-real_floor((anchor.y - coordinates.y0) * vertical_scale);
				offset_x = local_15 ? (real)real_ceiling((coordinates.x1 - anchor.x) * horizontal_scale) :
					(real)-real_floor((anchor.x - coordinates.x0) * horizontal_scale);
				vertices[local_13].x = horizontal_axis.x * offset_x + vertical_axis.x * offset_y + origin.x;
				vertices[local_13].y = horizontal_axis.y * offset_x + vertical_axis.y * offset_y + origin.y;
			}
			if (*(word const *)(arg_2 + 0x1e) & 1)
			{
				real local_18 = coordinates.x0;
				coordinates.x0 = coordinates.x1;
				coordinates.x1 = local_18;
			}
			if (*(word const *)(arg_2 + 0x1e) & 2)
			{
				real local_19 = coordinates.y0;
				coordinates.y0 = coordinates.y1;
				coordinates.y1 = local_19;
			}
			switch (*(word const *)(arg_2 + 0x60))
			{
			case 1:
				new_hud_set_colored_player(*(long const *)(arg_1 + 0x188));
				g_interface_draw_inputs.primary_bitmap_color = *(color3f const *)(arg_1 + 0x18c);
				break;
			case 2:
				new_hud_set_colored_player(*(long const *)(arg_1 + 0x1d4));
				g_interface_draw_inputs.primary_bitmap_color = *(color3f const *)(arg_1 + 0x1d8);
				break;
			case 3:
				g_interface_draw_inputs.primary_bitmap_color = *(color3f const *)(arg_1 + 0x18c);
				g_interface_draw_inputs.secondary_bitmap_color = *(color3f const *)(arg_1 + 0x18c);
				break;
			case 4:
				g_interface_draw_inputs.primary_bitmap_color = *(color3f const *)(arg_1 + 0x1d8);
				g_interface_draw_inputs.secondary_bitmap_color = *(color3f const *)(arg_1 + 0x1d8);
				break;
			case 5:
			{
				byte const *local_20 = (byte const *)g_new_hud_state + arg_0 * 0x6c;
				drawn = true;
				dword local_21[5] = {0, 0xff0000, 0xff00, 0xffff00, 0x7f00ff};
				dword const *palette = local_21;
				for (long local_22 = 0; local_22 <= 4; ++local_22)
				{
					bool local_47 = local_22 == 0;
					real local_23 = new_hud_clamp_shield_fraction(*(real const *)(arg_1 + 0x2c) - local_22);
					real local_24 = new_hud_clamp_shield_fraction(*(real const *)local_20 - local_22);
					bool local_25 = local_24 > local_23;
					real local_26 = local_25 ? *(real const *)(local_20 + 4) : -1.0f;
					real local_27 = local_26 < 0.0f ? 0.0f : new_hud_clamp_shield_fraction(1.0f - local_26);
					color3f local_28;
					local_28 = *(color3f const *)g_color_rgb_white;
					local_28.red *= local_27;
					local_28.green *= local_27;
					local_28.blue *= local_27;
					if (!local_25)
						local_24 = local_23;
					if (local_23 <= 0.0f && local_24 <= 0.0f)
						break;
					g_interface_draw_inputs.color.alpha = local_24;
					g_interface_draw_inputs.color.red = local_23;
					g_interface_draw_inputs.primary_bitmap_color = local_28;
					if (local_47)
					{
						if (new_hud_is_alternate_style(arg_0))
						{
							unpack_color3f(0x45059a, &g_interface_draw_inputs.secondary_bitmap_color);
							unpack_color3f(0x9c46c1, &g_interface_draw_inputs.tertiary_bitmap_color);
						}
						else
						{
							unpack_color3f(0x55aa, &g_interface_draw_inputs.secondary_bitmap_color);
							unpack_color3f(0x78f0, &g_interface_draw_inputs.tertiary_bitmap_color);
						}
					}
					else
					{
						unpack_color3f(*palette, &g_interface_draw_inputs.secondary_bitmap_color);
						unpack_color3f(*palette, &g_interface_draw_inputs.tertiary_bitmap_color);
					}
					interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
						*(long const *)(arg_2 + 0x24), bitmap_index, *(long const *)(arg_2 + 0x2c));
					++palette;
				}
				break;
			}
			case 7:
			{
				drawn = true;
				long local_29 = *(long const *)(arg_1 + 0x22c);
				if (local_29 > 0)
				{
					real repeat_span = (real)(local_29 - 1);
					real local_31 = repeat_span * ((real)(width + 1) * 0.5f);
					for (long local_32 = 0; local_32 < 4; ++local_32)
						vertices[local_32].x -= local_31;
					g_interface_draw_inputs.secondary_bitmap_color = *(color3f const *)g_color_rgb_black;
					for (long local_33 = 0; local_33 < *(long const *)(arg_1 + 0x22c); ++local_33)
					{
						unpack_color3f(*(dword const *)(arg_1 + 0x230 + local_33 * 4), &g_interface_draw_inputs.primary_bitmap_color);
						g_interface_draw_inputs.color.alpha = *(real const *)(arg_1 + 0x250 + local_33 * 4);
						interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
							*(long const *)(arg_2 + 0x24), bitmap_index, *(long const *)(arg_2 + 0x2c));
						for (long local_34 = 0; local_34 < 4; ++local_34)
							vertices[local_34].x += (real)(width + 1);
					}
				}
				break;
			}
			}
			if (*(word const *)(arg_2 + 0x1e) & 0x10)
			{
				real local_35 = vertices[1].x - vertices[0].x;
				real local_36 = vertices[2].y - vertices[1].y;
				for (long local_37 = 0; local_37 < 4; ++local_37)
				{
					bool local_46 = local_37 > 1;
					if (local_37 != 1 && local_37 != 2)
						vertices[local_37].x -= local_35 * 10.0f;
					if (!local_46)
						vertices[local_37].y -= local_36 * 10.0f;
				}
				coordinates.x0 -= (coordinates.x1 - coordinates.x0) * 10.0f;
				coordinates.y0 -= (coordinates.y1 - coordinates.y0) * 10.0f;
			}
			if (!drawn)
			{
				interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
					*(long const *)(arg_2 + 0x24), bitmap_index, *(long const *)(arg_2 + 0x2c));
				real local_38 = vertices[1].x - vertices[0].x;
				real local_39 = vertices[2].y - vertices[1].y;
				point2f local_40[4];
				memcpy(local_40, vertices, sizeof(local_40));
				if (*(word const *)(arg_2 + 0x1e) & 4)
				{
					for (long local_41 = 0; local_41 < 4; ++local_41)
						if (local_41 != 1 && local_41 != 2)
							vertices[local_41].x += local_38 * 2.0f;
					interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
						*(long const *)(arg_2 + 0x24), bitmap_index, *(long const *)(arg_2 + 0x2c));
				}
				memcpy(vertices, local_40, sizeof(local_40));
				if (*(word const *)(arg_2 + 0x1e) & 8)
				{
					for (long local_42 = 0; local_42 < 4; ++local_42)
						if (local_42 <= 1)
							vertices[local_42].y += local_39 * 2.0f;
					interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
						*(long const *)(arg_2 + 0x24), bitmap_index, *(long const *)(arg_2 + 0x2c));
				}
				memcpy(vertices, local_40, sizeof(local_40));
				if ((*(word const *)(arg_2 + 0x1e) & 4) && (*(word const *)(arg_2 + 0x1e) & 8))
				{
					for (long local_43 = 0; local_43 < 4; ++local_43)
					{
						bool local_46 = local_43 > 1;
						if (local_43 != 1 && local_43 != 2)
							vertices[local_43].x += local_38 * 2.0f;
						if (!local_46)
							vertices[local_43].y += local_39 * 2.0f;
					}
					interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
						*(long const *)(arg_2 + 0x24), bitmap_index, *(long const *)(arg_2 + 0x2c));
				}
			}
		}
	}
}
#pragma function(memcpy)
