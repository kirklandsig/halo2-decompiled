// @flags /O2 /arch:SSE /Gr
/* Draws what a cutscene lays over the picture: the letterbox bars, the titles and the subtitle. The state
   comes from g_cutscene_globals (cutscene_state.cpp), the titles and the texts from the scenario. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "render_view_records.h"
#include "globals.h"
#include "font_loading.h"
#include "cutscene_draw.h"
#include "render_device.h"
#include "cutscene_state.h"
#include "display_text.h"
#include "text_layout.h"
#include "localized_string_tables.h"
#include "interface_rectangle.h"
#include "window_manager.h"
#include "color_conversion.h"
#include "x87_round.h"

enum { k_subtitle_font = 9 };

/* The part of a 640 by 480 screen in which a subtitle stays: some televisions cut off the edges. */
enum
{
	k_subtitle_area_left = 48,
	k_subtitle_area_right = 592,
	k_subtitle_area_top = 36,
	k_subtitle_area_bottom = 444
};

#define k_subtitle_shadow_offset_x 1
#define k_subtitle_shadow_offset_y 2

// Draws the subtitle, if a player wants it, at the bottom of the area between the letterbox bars, with a
// black copy of the text behind it as a shadow.
// @retail 0x13cf00
void cutscene_draw_subtitle(void)
{
	if (cutscene_subtitles_are_wanted())
	{
		s_loaded_scenario *scenario = g_scenario;
		long line_count = 0;
		long line_spacing = font_table_entry_line_spacing(k_subtitle_font);
		text_style_reset();
		font_get(g_font_index_table[k_subtitle_font]);
		g_text_draw_state.font = k_subtitle_font;
		g_text_draw_state.style = NONE;
		g_text_draw_state.justification = _text_justification_center;
		g_text_draw_state.flags = k_text_wraps_flag;
		if (scenario && scenario->subtitle_strings_index != NONE)
		{
			s_cutscene_subtitle *subtitle = &g_cutscene_globals->subtitle;
			short_rectangle2d bounds;
			short_rectangle2d top_bar;
			short_rectangle2d bottom_bar;
			// Keep subtitles clear of the bars and screen edges.
			cutscene_letterbox_get_rectangles(&bounds, &top_bar, &bottom_bar);
			if (bounds.left <= k_subtitle_area_left)
			{
				bounds.left = k_subtitle_area_left;
			}
			if (bounds.right > k_subtitle_area_right)
			{
				bounds.right = k_subtitle_area_right;
			}
			if (bounds.top <= k_subtitle_area_top)
			{
				bounds.top = k_subtitle_area_top;
			}
			if (bounds.bottom > k_subtitle_area_bottom)
			{
				bounds.bottom = k_subtitle_area_bottom;
			}
			// Measure how many lines the translated subtitle needs.
			long string_handle = subtitle->string_handle;
			bool is_ready = false;
			word text[k_localized_text_capacity];
			if (string_handle)
			{
				text[0] = 0;
				localized_text_copy(scenario->subtitle_strings_index, string_handle, text);
				is_ready = text_string_is_ready(text, g_text_draw_state.font);
				if (is_ready)
				{
					short_rectangle2d ink_bounds;
					short_rectangle2d end_bounds;
					text_measure_string(text, &bounds, &ink_bounds, &end_bounds, 1.0f);
					line_count = (end_bounds.bottom - bounds.top) / line_spacing;
				}
			}
			/* Moving the top aligns the last line with the bottom of the area. */
			short text_bottom = bounds.bottom;
			bounds.top = (short)(text_bottom - line_spacing * line_count);
			string_handle = subtitle->string_handle;
			if (string_handle && is_ready)
			{
				text[0] = 0;
				color4f color;
				color.alpha = cutscene_subtitle_get_opacity(subtitle);
				localized_text_copy(scenario->subtitle_strings_index, string_handle, text);
				// The shadow falls below and to the right.
				short_rectangle2d shadow_bounds;
				shadow_bounds.left = bounds.left + k_subtitle_shadow_offset_x;
				shadow_bounds.right = bounds.right + k_subtitle_shadow_offset_x;
				shadow_bounds.top = bounds.top + k_subtitle_shadow_offset_y;
				shadow_bounds.bottom = (short)(text_bottom + k_subtitle_shadow_offset_y);
				color.red = 0.0f;
				color.green = 0.0f;
				color.blue = 0.0f;
				text_set_color(&color);
				text_draw_string(&shadow_bounds, (word const *)text, NULL, NULL, 0, 1.0f, 0, NULL);
				/* a light blue */
				color.red = 0.7607843f;
				color.green = 0.92941177f;
				color.blue = 1.0f;
				text_set_color(&color);
				text_draw_string(&bounds, (word const *)text, NULL, NULL, 0, 1.0f, 0, NULL);
			}
		}
	}
}

#include "slot_handler.h"

/* First limit white titles to this value. text_set_color applies the general brightness limit afterward. */
#define k_title_white_limit 0.8f
#define k_title_white_tolerance 0.0001f

#define k_letterbox_alpha_scale 255.0f
enum { k_letterbox_alpha_max = 255, k_letterbox_alpha_shift = 24 };

// Draws the letterbox bars, fading titles and subtitle. An open or queued screen of the window manager, such as
// a menu or a dialog, hides the bars. Titles waiting to appear have negative ticks and are transparent.
// @retail 0x13c780
void cutscene_draw_overlay(void)
{
	s_cutscene_globals *cutscene = g_cutscene_globals;
	if (cutscene)
	{
		/* The bars are black. The fade supplies their alpha byte. */
		if (cutscene->letterbox_fade > 0.0f && !window_manager_has_any_screen())
		{
			dword bar_color = (dword)(real_to_long(cutscene->letterbox_fade * k_letterbox_alpha_scale) < 0 ? 0 :
				real_to_long(cutscene->letterbox_fade * k_letterbox_alpha_scale) > k_letterbox_alpha_max ? k_letterbox_alpha_max :
				real_to_long(cutscene->letterbox_fade * k_letterbox_alpha_scale)) << k_letterbox_alpha_shift;
			short_rectangle2d screen;
			short_rectangle2d top_bar;
			short_rectangle2d bottom_bar;
			cutscene_letterbox_get_rectangles(&screen, &top_bar, &bottom_bar);
			interface_rectangle_fill(&top_bar, bar_color);
			interface_rectangle_fill(&bottom_bar, bar_color);
		}

		/* Titles use the scenario's font, colors and fade times. */
		for (long slot_index = 0; slot_index < k_cutscene_title_slot_count; slot_index++)
		{
			cutscene = g_cutscene_globals;
			s_title_state *title_state = &cutscene->titles[slot_index];
			if (title_state->index != NONE)
			{
				s_loaded_scenario *scenario = g_scenario;
				s_cutscene_title_definition *title = &(scenario->cutscene_titles)[title_state->index];
				long string_list_index = scenario->title_strings_index;
				if (string_list_index != NONE)
				{
					word text[k_localized_text_capacity];
					text[0] = 0;
					localized_text_copy(string_list_index, title->text_id, text);
					// Check glyphs in the current font. The title's own font is selected only after this check.
					if (text_string_is_ready(text, g_text_draw_state.font))
					{
						real opacity = 1.0f;
						short_rectangle2d const *bounds = &title->text_bounds;
						/* An empty rectangle selects the four shorts of the default HUD bounds. */
						if (bounds->right == bounds->left || bounds->bottom == bounds->top)
						{
							bounds = (short_rectangle2d *)g_hud_tag_settings->default_title_bounds;
						}

						/* the fade */
						real seconds_shown = title_state->ticks * g_game_time_globals->seconds_per_tick;
						if (title->fade_in_time > seconds_shown)
						{
							opacity = seconds_shown / title->fade_in_time;
						}
						else if (seconds_shown > title->fade_out_start_time)
						{
							opacity = 1.0f - (seconds_shown - title->fade_out_start_time) / title->fade_out_time;
						}
						if (0.0f > opacity)
						{
							opacity = 0.0f;
						}
						else if (opacity > 1.0f)
						{
							opacity = 1.0f;
						}

						/* the colors and the style */
						color4f text_color;
						color4f shadow_color;
						unpack_color3f(title->foreground_tint, &text_color.rgb);
						if (fabs(text_color.red - 1.0f) < k_title_white_tolerance &&
							fabs(text_color.green - 1.0f) < k_title_white_tolerance &&
							fabs(text_color.blue - 1.0f) < k_title_white_tolerance)
						{
							if (text_color.red > k_title_white_limit)
							{
								text_color.red = k_title_white_limit;
							}
							if (text_color.green > k_title_white_limit)
							{
								text_color.green = k_title_white_limit;
							}
							if (text_color.blue > k_title_white_limit)
							{
								text_color.blue = k_title_white_limit;
							}
						}
						unpack_color3f(title->backdrop_tint, &shadow_color.rgb);
						text_color.alpha = opacity;
						shadow_color.alpha = opacity;
						text_style_reset();
						long title_font = title->font_index;
						font_get(g_font_index_table[title_font]);
						g_text_draw_state.font = title_font;
						long title_justification = title->justification;
						g_text_draw_state.style = NONE;
						g_text_draw_state.justification = title_justification;
						g_text_draw_state.flags = k_text_wraps_flag;
						text_set_color(&text_color);
						text_set_shadow_color(&shadow_color);
						text_draw_string(bounds, (word const *)text, NULL, NULL, 0, 1.0f, 0, NULL);
					}
				}
			}
		}
	}
	cutscene_draw_subtitle();
}
