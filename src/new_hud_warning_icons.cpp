// @flags /O1 /Oi /Oy- /arch:SSE /Gr
/* Draws the warning icons of the HUD, such as those for low ammunition, in a row below the view's center. */

#include "bitmap_sequences.h"
#include "tag_links.h"
#include "hud_status.h"
#include "hud_widgets.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "interface_draw_inputs.h"
#include "real_math_types.h"
#include "map_marker_lists.h"
#include "globals.h"
#include <string.h>
#include "new_hud_warning_icons.h"
#include "hs_game_evaluators.h"
#include "timed_effects.h"
#include "sound_level_constants.h"
#include "new_hud_anchors.h"
#include "new_hud_state_and_layouts.h"
#include "interface_bitmap_quad.h"
#include "ui_widget_base.h"

/* How far below the center anchor the row of icons lies, in pixels. */
#define k_warning_icon_row_offset 50.0f

// Draws the warning icons of a local player that flash or fade out, in a centered row below the center of the
// view. An icon fades at full size before its space in the row closes. The shader gets the time left of the
// current flash in units of half a second, the normal length of a flash. The first flash can be longer or
// shorter (new_hud_flash_warning_icon), so its time can start above or below 1.
// @retail 0x200462
void new_hud_warning_icons_draw(long user_index)
{
	s_new_hud_user *user_state = &g_new_hud_state->users[user_index];

	/* First pass: which icons show, and how wide the row is. */
	real total_width = 0.0f;
	dword shown_icons = 0;
	long entry_index;
	for (entry_index = 0; entry_index < k_hud_warning_icon_count; entry_index++)
	{
		s_interface_pulse *pulse = user_state->pulses + entry_index;
		s_hud_warning_icon_definition *icon = &g_hud_tag_settings->warning_icons[entry_index];
		if (icon->bitmap_tag_index == NONE || icon->shader_tag_index == NONE ||
			(!pulse->flash_ticks && !pulse->fade_ticks))
			continue;
		s_bitmap_tag *bitmap_tag = g_tag_instances[icon->bitmap_tag_index & k_tag_index_mask].bitmap;
		long icon_bitmap_index = NONE;
		real width_fraction = 1.0f;
		if (icon->sequence_index >= 0 && icon->sequence_index < bitmap_tag->sequence_count)
		{
			s_bitmap_sequence *sequence = &bitmap_tag->sequences[icon->sequence_index];
			icon_bitmap_index = sequence->first_bitmap;
			if (sequence->sprite_count > 0)
			{
				s_bitmap_sprite *first_sprite = sequence->sprites;
				width_fraction = first_sprite->bounds.x1 - first_sprite->bounds.x0;
			}
		}
		else if (icon->sequence_index == 0 && bitmap_tag->sequence_count == 0 && bitmap_tag->bitmap_count > 0)
			icon_bitmap_index = 0;
		if (icon_bitmap_index != NONE)
		{
			shown_icons |= 1 << entry_index;
			real row_space_fraction = new_hud_icon_pulse_scale(pulse, true);
			s_bitmap_element *bitmap = &bitmap_tag->bitmaps[icon_bitmap_index];
			total_width += row_space_fraction * ((real)bitmap->width * width_fraction);
		}
	}

	/* Second pass: draw them from the left end of the row. */
	point2f position;
	new_hud_get_anchor_position(_hud_anchor_center, &position);
	position.x -= total_width * 0.5f;
	position.y += k_warning_icon_row_offset;
	for (entry_index = 0; entry_index < k_hud_warning_icon_count; entry_index++)
	{
		s_hud_warning_icon_definition *shown_icon = &g_hud_tag_settings->warning_icons[entry_index];
		if (!(shown_icons & (1 << entry_index)))
			continue;
		// The first sprite sets the visible part of the bitmap.
		s_bitmap_tag *shown_bitmap_tag = g_tag_instances[shown_icon->bitmap_tag_index & k_tag_index_mask].bitmap;
		short sequence_index = shown_icon->sequence_index;
		long bitmap_index = NONE;
		s_float_rect texture_bounds = {0.0f, 1.0f, 0.0f, 1.0f};
		if (sequence_index >= 0 && sequence_index < shown_bitmap_tag->sequence_count)
		{
			s_bitmap_sequence *shown_sequence = &shown_bitmap_tag->sequences[sequence_index];
			bitmap_index = shown_sequence->first_bitmap;
			if (shown_sequence->sprite_count > 0)
			{
				s_bitmap_sprite *sprite = shown_sequence->sprites;
				// Sprite bounds and texture rectangles both store x0, x1, y0, y1.
				texture_bounds = *(s_float_rect *)&sprite->bounds;
			}
		}
		else if (sequence_index == 0 && shown_bitmap_tag->sequence_count == 0 && shown_bitmap_tag->bitmap_count > 0)
			bitmap_index = 0;
		if (bitmap_index == NONE)
			continue;
		s_bitmap_element *shown_bitmap = &shown_bitmap_tag->bitmaps[bitmap_index];
		// The icon stays centered as its space shrinks.
		s_interface_pulse *shown_pulse = user_state->pulses + entry_index;
		real row_space_fraction = new_hud_icon_pulse_scale(shown_pulse, true);
		real half_width = (texture_bounds.x1 - texture_bounds.x0) * (real)shown_bitmap->width * 0.5f;
		real half_height = (texture_bounds.y1 - texture_bounds.y0) * (real)shown_bitmap->height * 0.5f;
		position.x += half_width * row_space_fraction;
		s_widget_quad quad;
		quad.corners[_quad_top_left].x = position.x - half_width;
		quad.corners[_quad_top_left].y = position.y - half_height;
		quad.corners[_quad_top_right].x = position.x + half_width;
		quad.corners[_quad_top_right].y = position.y - half_height;
		quad.corners[_quad_bottom_right].x = position.x + half_width;
		quad.corners[_quad_bottom_right].y = position.y + half_height;
		quad.corners[_quad_bottom_left].x = position.x - half_width;
		quad.corners[_quad_bottom_left].y = position.y + half_height;
		// These are inputs of the icon's shader. hud_opacity is that of the local player's
		// whole HUD, so the icon fades along with it.
		g_interface_draw_inputs.marker_color =
			player_get_marker_color(g_render_view_storage.view_context.local_user)->rgb;
		g_interface_draw_inputs.secondary_marker_color = *(color3f const *)g_color_rgb_green;
		g_interface_draw_inputs.marker_input = 0.0f;
		g_interface_draw_inputs.icon_timer_fraction =
			(real)shown_pulse->flash_ticks * g_game_time_globals->seconds_per_tick * g_hud_warning_flash_timer_scale;
		g_interface_draw_inputs.marker_opacity = new_hud_icon_pulse_fraction(shown_pulse,
			false) * g_interface_draw_inputs.hud_opacity[g_render_view_storage.view_context.local_user];
		interface_render_textured_widget(&quad, &texture_bounds,
			shown_icon->bitmap_tag_index, bitmap_index, shown_icon->shader_tag_index);
		position.x += half_width * row_space_fraction;
	}
}
