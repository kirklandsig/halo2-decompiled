// @flags /O1 /arch:SSE /Gr
/* Draws the bitmap widgets of the hud: places the image at its anchor, turns and scales it, and gives
   the shader the colors the widget asks for (score colors, shield layers or zone icons). */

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
/* the draw inputs the hud shaders read (g_interface_draw_inputs), as this file uses them */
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

PRIVATE __forceinline real new_hud_clamp_shield_fraction(real fraction)
{
	return fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction;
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

PRIVATE __forceinline real real_clamp_unit_interval(real value)
{
    real clamped_value = value;
    if (0.0f > value)
        clamped_value = 0.0f;
    else if (value > 1.0f)
        clamped_value = 1.0f;
    return clamped_value;
}

#pragma intrinsic(memcpy)
// Places the bitmap relative to the anchor at +0x1c using the layout offsets and pivots from +0x34 and
// the transform at +0x58. The bitmap tag and shader are at +0x24 and +0x2c. The color mode at +0x60
// selects values from the status filled in by hud_player_status_build.
// @retail 0x22aff1
void new_hud_draw_bitmap_widget(long local_player_index, byte const *status, byte const *widget, real const *widget_inputs)
{
	long layout_size = new_hud_get_layout_size(*(word const *)(widget + 0x1c));
	if (*(long const *)(widget + 0x2c) != NONE && *(long const *)(widget + 0x24) != NONE)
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
		new_hud_get_widget_bitmap(local_player_index, (s_new_hud_bitmap_widget const *)widget,
			&bitmap_index, &width, &height, &coordinates);
		if (bitmap_index != NONE)
		{
			drawn = false;
			new_hud_get_anchor_position(*(word const *)(widget + 0x1c), &origin);
			point2f_set(&horizontal_axis, 1.0f, 0.0f);
			point2f_set(&vertical_axis, 0.0f, 1.0f);
			switch (layout_size)
			{
			case 0:
				origin.x += *(short const *)(widget + 0x34);
				origin.y += *(short const *)(widget + 0x36);
				anchor.x = coordinates.x0 + (coordinates.x1 - coordinates.x0) * *(real const *)(widget + 0x40);
				anchor.y = coordinates.y0 + (coordinates.y1 - coordinates.y0) * *(real const *)(widget + 0x44);
				break;
			case 1:
				origin.x += *(short const *)(widget + 0x38);
				origin.y += *(short const *)(widget + 0x3a);
				anchor.x = coordinates.x0 + (coordinates.x1 - coordinates.x0) * *(real const *)(widget + 0x48);
				anchor.y = coordinates.y0 + (coordinates.y1 - coordinates.y0) * *(real const *)(widget + 0x4c);
				break;
			case 2:
				origin.x += *(short const *)(widget + 0x3c);
				origin.y += *(short const *)(widget + 0x3e);
				anchor.x = coordinates.x0 + (coordinates.x1 - coordinates.x0) * *(real const *)(widget + 0x50);
				anchor.y = coordinates.y0 + (coordinates.y1 - coordinates.y0) * *(real const *)(widget + 0x54);
				break;
			}
			g_interface_draw_inputs.color = *(color4f const *)widget_inputs;
			new_hud_apply_widget_transform((s_widget_transform_block const *)(widget + 0x58), &origin, &horizontal_axis, &vertical_axis);
			real vertical_scale = (real)height;
			long corner_index = 0;
			real horizontal_scale = (real)width;
			for (; corner_index < 4; ++corner_index)
			{
				bool at_bottom = corner_index > 1;
				bool at_right = corner_index == 1 || corner_index == 2;
				real offset_y;
				real offset_x;
				offset_y = at_bottom ? (real)real_ceiling((coordinates.y1 - anchor.y) * vertical_scale) :
					(real)-real_floor((anchor.y - coordinates.y0) * vertical_scale);
				offset_x = at_right ? (real)real_ceiling((coordinates.x1 - anchor.x) * horizontal_scale) :
					(real)-real_floor((anchor.x - coordinates.x0) * horizontal_scale);
				vertices[corner_index].x = horizontal_axis.x * offset_x + vertical_axis.x * offset_y + origin.x;
				vertices[corner_index].y = horizontal_axis.y * offset_x + vertical_axis.y * offset_y + origin.y;
			}
			/* Flags 1 and 2 flip the texture horizontally and vertically, respectively. */
			if (*(word const *)(widget + 0x1e) & 1)
			{
				real previous_x0 = coordinates.x0;
				coordinates.x0 = coordinates.x1;
				coordinates.x1 = previous_x0;
			}
			if (*(word const *)(widget + 0x1e) & 2)
			{
				real previous_y0 = coordinates.y0;
				coordinates.y0 = coordinates.y1;
				coordinates.y1 = previous_y0;
			}
			switch (*(word const *)(widget + 0x60))
			{
			case 1:
				new_hud_set_colored_player(*(long const *)(status + 0x188));
				g_interface_draw_inputs.primary_bitmap_color = *(color3f const *)(status + 0x18c);
				break;
			case 2:
				new_hud_set_colored_player(*(long const *)(status + 0x1d4));
				g_interface_draw_inputs.primary_bitmap_color = *(color3f const *)(status + 0x1d8);
				break;
			case 3:
				g_interface_draw_inputs.primary_bitmap_color = *(color3f const *)(status + 0x18c);
				g_interface_draw_inputs.secondary_bitmap_color = *(color3f const *)(status + 0x18c);
				break;
			case 4:
				g_interface_draw_inputs.primary_bitmap_color = *(color3f const *)(status + 0x1d8);
				g_interface_draw_inputs.secondary_bitmap_color = *(color3f const *)(status + 0x1d8);
				break;
			/* Each shield layer is one full charge. An overcharged shield fills up to four more
			   layers. The shader gets both the current level and the level held after a loss. */
			case 5:
			{
				byte const *shield_state = (byte const *)g_new_hud_state + local_player_index * 0x6c;
				drawn = true;
				dword layer_colors[5] = {0, 0xff0000, 0xff00, 0xffff00, 0x7f00ff};
				dword const *palette = layer_colors;
				for (long layer = 0; layer <= 4; ++layer)
				{
					bool is_first_layer = layer == 0;
					real shield_fraction = new_hud_clamp_shield_fraction(*(real const *)(status + 0x2c) - layer);
					real shown_fraction = new_hud_clamp_shield_fraction(*(real const *)shield_state - layer);
					bool is_draining = shown_fraction > shield_fraction;
					real fade_time = is_draining ? *(real const *)(shield_state + 4) : -1.0f;
					real fade_brightness = fade_time < 0.0f ? 0.0f : new_hud_clamp_shield_fraction(1.0f - fade_time);
					color3f fade_color;
					fade_color = *(color3f const *)g_color_rgb_white;
					fade_color.red *= fade_brightness;
					fade_color.green *= fade_brightness;
					fade_color.blue *= fade_brightness;
					if (!is_draining)
						shown_fraction = shield_fraction;
					if (shield_fraction <= 0.0f && shown_fraction <= 0.0f)
						break;
					g_interface_draw_inputs.color.alpha = shown_fraction;
					g_interface_draw_inputs.color.red = shield_fraction;
					g_interface_draw_inputs.primary_bitmap_color = fade_color;
					if (is_first_layer)
					{
						if (new_hud_is_alternate_style(local_player_index))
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
						*(long const *)(widget + 0x24), bitmap_index, *(long const *)(widget + 0x2c));
					++palette;
				}
				break;
			}
			/* Each zone in the centered row uses its own color and progress as opacity. */
			case 7:
			{
				drawn = true;
				long zone_count = *(long const *)(status + 0x22c);
				if (zone_count > 0)
				{
					real repeat_span = (real)(zone_count - 1);
					real centering_offset = repeat_span * ((real)(width + 1) * 0.5f);
					for (long centered_corner = 0; centered_corner < 4; ++centered_corner)
						vertices[centered_corner].x -= centering_offset;
					g_interface_draw_inputs.secondary_bitmap_color = *(color3f const *)g_color_rgb_black;
					for (long zone_index = 0; zone_index < *(long const *)(status + 0x22c); ++zone_index)
					{
						unpack_color3f(*(dword const *)(status + 0x230 + zone_index * 4), &g_interface_draw_inputs.primary_bitmap_color);
						g_interface_draw_inputs.color.alpha = *(real const *)(status + 0x250 + zone_index * 4);
						interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
							*(long const *)(widget + 0x24), bitmap_index, *(long const *)(widget + 0x2c));
						for (long advanced_corner = 0; advanced_corner < 4; ++advanced_corner)
							vertices[advanced_corner].x += (real)(width + 1);
					}
				}
				break;
			}
			}
			/* Shields and zones are already drawn. For other widgets, flag 0x10 extends the image
			   ten widths left and ten heights up. Flags 4 and 8 add mirrored copies to the right
			   and below, including the opposite corner when both are set. */
			if (*(word const *)(widget + 0x1e) & 0x10)
			{
				real extended_width = vertices[1].x - vertices[0].x;
				real extended_height = vertices[2].y - vertices[1].y;
				for (long extended_corner = 0; extended_corner < 4; ++extended_corner)
				{
					bool is_lower_corner = extended_corner > 1;
					if (extended_corner != 1 && extended_corner != 2)
						vertices[extended_corner].x -= extended_width * 10.0f;
					if (!is_lower_corner)
						vertices[extended_corner].y -= extended_height * 10.0f;
				}
				coordinates.x0 -= (coordinates.x1 - coordinates.x0) * 10.0f;
				coordinates.y0 -= (coordinates.y1 - coordinates.y0) * 10.0f;
			}
			if (!drawn)
			{
				interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
					*(long const *)(widget + 0x24), bitmap_index, *(long const *)(widget + 0x2c));
				real quad_width = vertices[1].x - vertices[0].x;
				real quad_height = vertices[2].y - vertices[1].y;
				point2f drawn_vertices[4];
				memcpy(drawn_vertices, vertices, sizeof(drawn_vertices));
				if (*(word const *)(widget + 0x1e) & 4)
				{
					for (long side_corner = 0; side_corner < 4; ++side_corner)
						if (side_corner != 1 && side_corner != 2)
							vertices[side_corner].x += quad_width * 2.0f;
					interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
						*(long const *)(widget + 0x24), bitmap_index, *(long const *)(widget + 0x2c));
				}
				memcpy(vertices, drawn_vertices, sizeof(drawn_vertices));
				if (*(word const *)(widget + 0x1e) & 8)
				{
					for (long upper_corner = 0; upper_corner < 4; ++upper_corner)
						if (upper_corner <= 1)
							vertices[upper_corner].y += quad_height * 2.0f;
					interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
						*(long const *)(widget + 0x24), bitmap_index, *(long const *)(widget + 0x2c));
				}
				memcpy(vertices, drawn_vertices, sizeof(drawn_vertices));
				if ((*(word const *)(widget + 0x1e) & 4) && (*(word const *)(widget + 0x1e) & 8))
				{
					for (long opposite_corner = 0; opposite_corner < 4; ++opposite_corner)
					{
						bool is_lower_corner = opposite_corner > 1;
						if (opposite_corner != 1 && opposite_corner != 2)
							vertices[opposite_corner].x += quad_width * 2.0f;
						if (!is_lower_corner)
							vertices[opposite_corner].y += quad_height * 2.0f;
					}
					interface_render_textured_widget((s_widget_quad const *)vertices, (s_float_rect const *)&coordinates,
						*(long const *)(widget + 0x24), bitmap_index, *(long const *)(widget + 0x2c));
				}
			}
		}
	}
}
#pragma function(memcpy)
