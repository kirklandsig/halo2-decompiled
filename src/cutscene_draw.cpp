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

enum
{
	_cutscene_subtitle_font = 9,
	k_text_flag_wrap_lines = 1,
	k_subtitle_left_limit = 48,
	k_subtitle_right_limit = 592,
	k_subtitle_top_limit = 36,
	k_subtitle_bottom_limit = 444,
	k_cutscene_text_length = 256,
	k_cutscene_title_slot_count = 4
};

#define k_subtitle_shadow_offset_x 1
#define k_subtitle_shadow_offset_y 2

// Draws the subtitle, if a player wants it, at the bottom of the area between the letterbox bars, with a
// black copy of the text behind it as a shadow. The initial bounds stay within x 48 to 592 and y 36 to 444.
// @retail 0x13cf00
void cutscene_draw_subtitle(void)
{
	if (cutscene_subtitles_are_wanted())
	{
		s_loaded_scenario *scenario = g_scenario;
		long line_count = 0;
		long line_spacing = font_table_entry_line_spacing(_cutscene_subtitle_font);
		text_style_reset();
		font_get(g_font_index_table[_cutscene_subtitle_font]);
		g_text_draw_state.font = _cutscene_subtitle_font;
		g_text_draw_state.style = NONE;
		g_text_draw_state.justification = _text_justification_center;
		g_text_draw_state.flags = k_text_flag_wrap_lines;
		if (scenario && scenario->subtitle_strings_index != NONE)
		{
			/* The s_display_text record holds the subtitle handle and the seconds left. */
			byte *subtitle = (byte *)g_cutscene_globals + 0x18;
			short_rectangle2d bounds;
			short_rectangle2d top_bar;
			short_rectangle2d bottom_bar;
			cutscene_letterbox_get_rectangles(&bounds, &top_bar, &bottom_bar);
			if (bounds.left <= k_subtitle_left_limit)
			{
				bounds.left = k_subtitle_left_limit;
			}
			if (bounds.right > k_subtitle_right_limit)
			{
				bounds.right = k_subtitle_right_limit;
			}
			if (bounds.top <= k_subtitle_top_limit)
			{
				bounds.top = k_subtitle_top_limit;
			}
			if (bounds.bottom > k_subtitle_bottom_limit)
			{
				bounds.bottom = k_subtitle_bottom_limit;
			}
			long string_handle = *(long *)subtitle;
			bool is_ready = false;
			word text[k_cutscene_text_length];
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
			string_handle = *(long *)subtitle;
			if (string_handle && is_ready)
			{
				text[0] = 0;
				color4f color;
				color.alpha = display_text_get_alpha((s_display_text *)subtitle);
				localized_text_copy(scenario->subtitle_strings_index, string_handle, text);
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
				color.red = 0.76078433f;
				color.green = 0.92941177f;
				color.blue = 1.0f;
				text_set_color(&color);
				text_draw_string(&bounds, (word const *)text, NULL, NULL, 0, 1.0f, 0, NULL);
			}
		}
	}
}

/* A title of the scenario. fade_out_start_time counts in seconds from the moment the title appears; the other
   two times are the lengths of its fades, in seconds. */
struct s_cutscene_title_definition
{
	long text_id;
	short_rectangle2d text_bounds;
	short justification;
	short font_index;
	dword foreground_tint;
	dword backdrop_tint;
	real fade_in_time;
	real fade_out_start_time;
	real fade_out_time;
};

#include "slot_handler.h"

// Draws the bars, fading titles and subtitle. A current or pending window screen suppresses the bars.
// Titles waiting to appear have negative ticks and are transparent.
// @retail 0x13c780
void cutscene_draw_overlay(void)
{
	byte *cutscene = (byte *)g_cutscene_globals;
	if (cutscene)
	{
		// Draw the top and bottom letterbox bars unless a menu screen is open.
		if (*(real *)cutscene > 0.0f && !window_manager_has_any_screen())
		{
			dword bar_color = (dword)(real_to_long(*(real *)cutscene * 255.0f) < 0 ? 0 :
				real_to_long(*(real *)cutscene * 255.0f) > 255 ? 255 : real_to_long(*(real *)cutscene * 255.0f)) << 24;
			short_rectangle2d screen;
			short_rectangle2d top_bar;
			short_rectangle2d bottom_bar;
			cutscene_letterbox_get_rectangles(&screen, &top_bar, &bottom_bar);
			interface_rectangle_fill(&top_bar, bar_color);
			interface_rectangle_fill(&bottom_bar, bar_color);
		}
		// Draw each active scenario title with its fade opacity and style.
		for (long slot_index = 0; slot_index < k_cutscene_title_slot_count; slot_index++)
		{
			cutscene = (byte *)g_cutscene_globals;
			/* Each slot holds a scenario title index and a signed tick count. */
			short *title_state = (short *)(cutscene + 8 + slot_index * 4);
			if (title_state[0] != NONE)
			{
				s_loaded_scenario *scenario = g_scenario;
				s_cutscene_title_definition *title = &(scenario->cutscene_titles)[title_state[0]];
				long string_list_index = scenario->title_strings_index;
				if (string_list_index != NONE)
				{
					word text[k_cutscene_text_length];
					text[0] = 0;
					localized_text_copy(string_list_index, title->text_id, text);
					if (text_string_is_ready(text, g_text_draw_state.font))
					{
						real opacity = 1.0f;
						short_rectangle2d const *bounds = &title->text_bounds;
						/* An empty rectangle selects the default HUD bounds. */
						if (bounds->right == bounds->left || bounds->bottom == bounds->top)
						{
							bounds = (short_rectangle2d *)((byte *)g_hud_tag_settings + 0x29c);
						}
						real seconds_shown = title_state[1] * g_game_time_globals->seconds_per_tick;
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
						color4f text_color;
						color4f shadow_color;
						unpack_color3f(title->foreground_tint, (color3f *)&text_color.red);
						/* White text is dimmed to 0.8. */
						if (fabs(text_color.red - 1.0f) < 0.0001f && fabs(text_color.green - 1.0f) < 0.0001f && fabs(text_color.blue - 1.0f) < 0.0001f)
						{
							if (text_color.red > 0.8f)
							{
								text_color.red = 0.8f;
							}
							if (text_color.green > 0.8f)
							{
								text_color.green = 0.8f;
							}
							if (text_color.blue > 0.8f)
							{
								text_color.blue = 0.8f;
							}
						}
						unpack_color3f(title->backdrop_tint, (color3f *)&shadow_color.red);
						text_color.alpha = opacity;
						shadow_color.alpha = opacity;
						text_style_reset();
						long title_font = title->font_index;
						font_get(g_font_index_table[title_font]);
						g_text_draw_state.font = title_font;
						long title_justification = title->justification;
						g_text_draw_state.style = NONE;
						g_text_draw_state.justification = title_justification;
						g_text_draw_state.flags = k_text_flag_wrap_lines;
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
