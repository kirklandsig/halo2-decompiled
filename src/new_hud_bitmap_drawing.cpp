// @flags /O1 /arch:SSE /Gr
/* Draws HUD bitmap widgets. Start at new_hud_draw_bitmap_widget.
   It places, turns and scales the image, then selects the shader colors from the player's status.
   The color switch draws shield layers and zone icons itself. A zone is a territory of the Territories
   game type. Other images can have mirrored copies. */

#include "hud_status.h"
#include "hud_widgets.h"
#include "base_definitions.h"
#include "interface_draw_inputs.h"
#include "real_math_types.h"
#include "globals.h"
#include <string.h>
#include "layout_checks.h"
#include "new_hud_bitmap_drawing.h"
#include "hs_game_evaluators.h"
#include "new_hud_state_and_layouts.h"
#include "new_hud_bitmap_and_sound.h"
#include "new_hud_anchors.h"
#include "new_hud_widget_layout.h"
#include "view_projection_and_weather.h"
#include "interface_bitmap_quad.h"
#include "color_conversion.h"
#include "new_hud_player_style.h"
#include "new_hud_player_icon.h"

/* A shield is drawn in layers of one full charge each. An overcharged shield fills up to four more. */
enum { k_shield_layer_count = 5 };

/* The two colors of the first shield layer in each hud style, as red, green and blue bytes. */
enum
{
	k_shield_color = 0x0055aa,
	k_shield_second_color = 0x0078f0,
	k_alternate_style_shield_color = 0x45059a,
	k_alternate_style_shield_second_color = 0x9c46c1
};

/* An image with k_hud_bitmap_extend_flag grows by this many of its widths and heights, except for shields and zones. */
#define k_extended_image_count 10.0f

// Returns the part of a single shield layer that is filled, from zero to one.
PRIVATE __forceinline real new_hud_clamp_shield_fraction(real fraction)
{
	return fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction;
}

#pragma intrinsic(memcpy)
// Draws a bitmap widget: places the image's pivot at the anchor, moved by the offset for the layout size,
// applies the widget's functions and gives the shader the colors that the widget selects from the status.
// widget_inputs holds the four numbers that the widget selects (e_hud_widget_input), not a color.
// @retail 0x22aff1
void new_hud_draw_bitmap_widget(long local_player_index, s_hud_player_status const *status,
	s_new_hud_bitmap_widget const *widget, color4f const *widget_inputs)
{
	long layout_size = new_hud_get_layout_size(widget->anchor);
	if (widget->shader_index != NONE && widget->bitmap_tag != NONE)
	{
		point2f horizontal_axis;
		s_widget_quad quad;
		point2f vertical_axis;
		long height;
		point2f pivot;
		long bitmap_index;
		point2f origin;
		long width;
		// The bitmap lookup uses box2f. Drawing takes the same x0, x1, y0, y1 as an s_float_rect.
		box2f coordinates;
		bool skip_standard_draw;
		new_hud_get_widget_bitmap(local_player_index, widget,
			&bitmap_index, &width, &height, &coordinates);
		if (bitmap_index != NONE)
		{
			/* The anchor on the screen and the pivot in the texture, for the layout size. */
			skip_standard_draw = false;
			new_hud_get_anchor_position(widget->anchor, &origin);
			point2f_set(&horizontal_axis, 1.0f, 0.0f);
			point2f_set(&vertical_axis, 0.0f, 1.0f);
			switch (layout_size)
			{
			case _hud_layout_full_screen:
				origin.x += widget->full_x;
				origin.y += widget->full_y;
				pivot.x = coordinates.x0 + (coordinates.x1 - coordinates.x0) * widget->full_pivot.x;
				pivot.y = coordinates.y0 + (coordinates.y1 - coordinates.y0) * widget->full_pivot.y;
				break;
			case _hud_layout_half_screen:
				origin.x += widget->half_x;
				origin.y += widget->half_y;
				pivot.x = coordinates.x0 + (coordinates.x1 - coordinates.x0) * widget->half_pivot.x;
				pivot.y = coordinates.y0 + (coordinates.y1 - coordinates.y0) * widget->half_pivot.y;
				break;
			case _hud_layout_quarter_screen:
				origin.x += widget->quarter_x;
				origin.y += widget->quarter_y;
				pivot.x = coordinates.x0 + (coordinates.x1 - coordinates.x0) * widget->quarter_pivot.x;
				pivot.y = coordinates.y0 + (coordinates.y1 - coordinates.y0) * widget->quarter_pivot.y;
				break;
			}
			g_interface_draw_inputs.packed_widget_inputs = *widget_inputs;
			new_hud_apply_widget_transform(&widget->transform, &origin, &horizontal_axis, &vertical_axis);

			/* The four corners, in whole pixels from the pivot. */
			real vertical_scale = (real)height;
			long corner_index = 0;
			real horizontal_scale = (real)width;
			for (; corner_index < k_quad_corner_count; ++corner_index)
			{
				bool at_bottom = corner_index > _quad_top_right;
				bool at_right = corner_index == _quad_top_right || corner_index == _quad_bottom_right;
				real offset_y;
				real offset_x;
				offset_y = at_bottom ? (real)real_ceiling((coordinates.y1 - pivot.y) * vertical_scale) :
					(real)-real_floor((pivot.y - coordinates.y0) * vertical_scale);
				offset_x = at_right ? (real)real_ceiling((coordinates.x1 - pivot.x) * horizontal_scale) :
					(real)-real_floor((pivot.x - coordinates.x0) * horizontal_scale);
				quad.corners[corner_index].x = horizontal_axis.x * offset_x + vertical_axis.x * offset_y + origin.x;
				quad.corners[corner_index].y = horizontal_axis.y * offset_x + vertical_axis.y * offset_y + origin.y;
			}

			if (widget->flags & k_hud_bitmap_flip_horizontal_flag)
			{
				real previous_x0 = coordinates.x0;
				coordinates.x0 = coordinates.x1;
				coordinates.x1 = previous_x0;
			}
			if (widget->flags & k_hud_bitmap_flip_vertical_flag)
			{
				real previous_y0 = coordinates.y0;
				coordinates.y0 = coordinates.y1;
				coordinates.y1 = previous_y0;
			}

			// Shields and zones bypass the standard draw even when there are no layers or zones.
			// The global white and black triples store RGB in the three coordinates of a point.
			switch (widget->color_source)
			{
			case _hud_color_player_appearance:
				new_hud_set_colored_player(status->player_index);
				g_interface_draw_inputs.primary_bitmap_color = status->color;
				break;
			case _hud_color_rival_appearance:
				new_hud_set_colored_player(status->rival_index);
				g_interface_draw_inputs.primary_bitmap_color = status->rival_color;
				break;
			case _hud_color_player:
				g_interface_draw_inputs.primary_bitmap_color = status->color;
				g_interface_draw_inputs.secondary_bitmap_color = status->color;
				break;
			case _hud_color_rival:
				g_interface_draw_inputs.primary_bitmap_color = status->rival_color;
				g_interface_draw_inputs.secondary_bitmap_color = status->rival_color;
				break;
			/* The shader gets both the current level of each layer and the level held after a loss. */
			case _hud_color_shield_layers:
			{
				// The local player's entry in s_new_hud_globals::users. The byte calculation stands to match the
				// original's code.
				byte const *shield_data = (byte const *)g_new_hud_state + local_player_index * sizeof(s_new_hud_user);
				s_new_hud_user const *shield_state = (s_new_hud_user const *)shield_data;
				skip_standard_draw = true;
				/* The layers of an overcharge are red, green, yellow and violet. The first layer takes the colors of the
				   hud's style instead of the zero here. */
				dword layer_colors[k_shield_layer_count] = {0, 0xff0000, 0xff00, 0xffff00, 0x7f00ff};
				dword const *palette = layer_colors;
				for (long layer = 0; layer <= k_shield_layer_count - 1; ++layer)
				{
					bool is_first_layer = layer == 0;
					real shield_fraction = new_hud_clamp_shield_fraction(status->shield_vitality - layer);
					real shown_fraction = new_hud_clamp_shield_fraction(shield_state->shown_shield - layer);
					bool is_draining = shown_fraction > shield_fraction;
					real fade_time = is_draining ? shield_state->shield_fade_time : k_no_shield_fade;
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
					g_interface_draw_inputs.widget_inputs[0] = shown_fraction;
					g_interface_draw_inputs.widget_inputs[1] = shield_fraction;
					g_interface_draw_inputs.primary_bitmap_color = fade_color;
					if (is_first_layer)
					{
						if (new_hud_is_alternate_style(local_player_index))
						{
							unpack_color3f(k_alternate_style_shield_color,
								&g_interface_draw_inputs.secondary_bitmap_color);
							unpack_color3f(k_alternate_style_shield_second_color,
								&g_interface_draw_inputs.tertiary_bitmap_color);
						}
						else
						{
							unpack_color3f(k_shield_color, &g_interface_draw_inputs.secondary_bitmap_color);
							unpack_color3f(k_shield_second_color, &g_interface_draw_inputs.tertiary_bitmap_color);
						}
					}
					else
					{
						unpack_color3f(*palette, &g_interface_draw_inputs.secondary_bitmap_color);
						unpack_color3f(*palette, &g_interface_draw_inputs.tertiary_bitmap_color);
					}
					interface_render_textured_widget(&quad,
						(s_float_rect const *)&coordinates,
						widget->bitmap_tag, bitmap_index, widget->shader_index);
					++palette;
				}
				break;
			}
			/* Each zone in the centered row gives the shader its own color and progress. */
			case _hud_color_zones:
			{
				skip_standard_draw = true;
				long zone_count = status->zone_count;
				if (zone_count > 0)
				{
					real repeat_span = (real)(zone_count - 1);
					real centering_offset = repeat_span * ((real)(width + 1) * 0.5f);
					for (long centered_corner = 0; centered_corner < k_quad_corner_count; ++centered_corner)
						quad.corners[centered_corner].x -= centering_offset;
					g_interface_draw_inputs.secondary_bitmap_color = *(color3f const *)g_color_rgb_black;
					for (long zone_index = 0; zone_index < status->zone_count; ++zone_index)
					{
						unpack_color3f(status->zone_colors[zone_index], &g_interface_draw_inputs.primary_bitmap_color);
						g_interface_draw_inputs.widget_inputs[0] = status->zone_progress[zone_index];
						interface_render_textured_widget(&quad,
							(s_float_rect const *)&coordinates,
							widget->bitmap_tag, bitmap_index, widget->shader_index);
						for (long advanced_corner = 0; advanced_corner < k_quad_corner_count; ++advanced_corner)
							quad.corners[advanced_corner].x += (real)(width + 1);
					}
				}
				break;
			}
			}

			/* Extend the image to the left and upwards. */
			if (widget->flags & k_hud_bitmap_extend_flag)
			{
				real extended_width = quad.corners[_quad_top_right].x - quad.corners[_quad_top_left].x;
				real extended_height = quad.corners[_quad_bottom_right].y - quad.corners[_quad_top_right].y;
				for (long extended_corner = 0; extended_corner < k_quad_corner_count; ++extended_corner)
				{
					bool is_lower_corner = extended_corner > _quad_top_right;
					if (extended_corner != _quad_top_right && extended_corner != _quad_bottom_right)
						quad.corners[extended_corner].x -= extended_width * k_extended_image_count;
					if (!is_lower_corner)
						quad.corners[extended_corner].y -= extended_height * k_extended_image_count;
				}
				coordinates.x0 -= (coordinates.x1 - coordinates.x0) * k_extended_image_count;
				coordinates.y0 -= (coordinates.y1 - coordinates.y0) * k_extended_image_count;
			}

			/* Draw the image, and its mirrored copies to the right, below and in the opposite corner. */
			if (!skip_standard_draw)
			{
				interface_render_textured_widget(&quad, (s_float_rect const *)&coordinates,
					widget->bitmap_tag, bitmap_index, widget->shader_index);
				real quad_width = quad.corners[_quad_top_right].x - quad.corners[_quad_top_left].x;
				real quad_height = quad.corners[_quad_bottom_right].y - quad.corners[_quad_top_right].y;
				point2f drawn_vertices[k_quad_corner_count];
				memcpy(drawn_vertices, quad.corners, sizeof(drawn_vertices));
				if (widget->flags & k_hud_bitmap_mirror_right_flag)
				{
					for (long side_corner = 0; side_corner < k_quad_corner_count; ++side_corner)
						if (side_corner != _quad_top_right && side_corner != _quad_bottom_right)
							quad.corners[side_corner].x += quad_width * 2.0f;
					interface_render_textured_widget(&quad,
						(s_float_rect const *)&coordinates,
						widget->bitmap_tag, bitmap_index, widget->shader_index);
				}
				memcpy(quad.corners, drawn_vertices, sizeof(drawn_vertices));
				if (widget->flags & k_hud_bitmap_mirror_below_flag)
				{
					for (long upper_corner = 0; upper_corner < k_quad_corner_count; ++upper_corner)
						if (upper_corner <= _quad_top_right)
							quad.corners[upper_corner].y += quad_height * 2.0f;
					interface_render_textured_widget(&quad,
						(s_float_rect const *)&coordinates,
						widget->bitmap_tag, bitmap_index, widget->shader_index);
				}
				memcpy(quad.corners, drawn_vertices, sizeof(drawn_vertices));
				if ((widget->flags & k_hud_bitmap_mirror_right_flag) &&
					(widget->flags & k_hud_bitmap_mirror_below_flag))
				{
					for (long opposite_corner = 0; opposite_corner < k_quad_corner_count; ++opposite_corner)
					{
						bool is_lower_corner = opposite_corner > _quad_top_right;
						if (opposite_corner != _quad_top_right && opposite_corner != _quad_bottom_right)
							quad.corners[opposite_corner].x += quad_width * 2.0f;
						if (!is_lower_corner)
							quad.corners[opposite_corner].y += quad_height * 2.0f;
					}
					interface_render_textured_widget(&quad,
						(s_float_rect const *)&coordinates,
						widget->bitmap_tag, bitmap_index, widget->shader_index);
				}
			}
		}
	}
}
#pragma function(memcpy)
