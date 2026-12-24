// @flags /O2 /arch:SSE /Gr
/* Draws what a cutscene lays over the picture: the letterbox bars, the titles and the subtitle. The state
   comes from g_cutscene_globals (cutscene_state.cpp), the titles and the texts from the scenario. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "render_view_records.h"
#include "globals.h"
#include "font_loading.h"

struct short_rectangle2d;
void text_draw_string(short_rectangle2d const *bounds, word const *text, void const *clip, void const *position, long line_gap, real scale, long color, void const *shadow);

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
struct s_display_text;
real display_text_get_alpha(s_display_text const *text);
bool cutscene_subtitles_are_wanted(void);
void cutscene_letterbox_get_rectangles(short_rectangle2d *screen, short_rectangle2d *top_bar, short_rectangle2d *bottom_bar);
void text_style_reset(void);
void localized_text_copy(long tag_index, long string_handle, word *buffer);
bool text_string_is_ready(word const *string, long font);
void text_measure_string(word const *text, short_rectangle2d const *bounds, short_rectangle2d *ink_bounds, short_rectangle2d *end_bounds, real scale);
void text_set_color(color4f const *color);

long font_table_entry_line_spacing(long font);

// Draws the subtitle, if a player wants it, at the bottom of the area between the letterbox bars, with a
// black copy of the text behind it as a shadow. The area is kept inside x 48 to 592 and y 36 to 444.
// @retail 0x13cf00
void cutscene_draw_subtitle(void)
{
	if (cutscene_subtitles_are_wanted())
	{
		byte *scenario = (byte *)g_scenario;
		long line_count = 0;
		long line_spacing = font_table_entry_line_spacing(9);
		text_style_reset();
		font_get(g_font_index_table[9]);
		g_text_draw_state.font = 9;
		g_text_draw_state.style = NONE;
		g_text_draw_state.justification = 2;
		g_text_draw_state.flags = 1;
		if (scenario && *(long *)(scenario + 0x35c) != NONE)
		{
			/* the string handle of the subtitle, then the seconds it has left (s_display_text) */
			byte *subtitle = (byte *)g_cutscene_globals + 0x18;
			short_rectangle2d bounds, top_bar, bottom_bar;
			cutscene_letterbox_get_rectangles(&bounds, &top_bar, &bottom_bar);
			if (bounds.left <= 48)
				bounds.left = 48;
			if (bounds.right > 592)
				bounds.right = 592;
			if (bounds.top <= 36)
				bounds.top = 36;
			if (bounds.bottom > 444)
				bounds.bottom = 444;
			long string_handle = *(long *)subtitle;
			bool is_ready = false;
			word text[256];
			if (string_handle)
			{
				text[0] = 0;
				localized_text_copy(*(long *)(scenario + 0x35c), string_handle, text);
				is_ready = text_string_is_ready(text, g_text_draw_state.font);
				if (is_ready)
				{
					short_rectangle2d ink_bounds, end_bounds;
					text_measure_string(text, &bounds, &ink_bounds, &end_bounds, 1.0f);
					line_count = (end_bounds.bottom - bounds.top) / line_spacing;
				}
			}
			/* the top moves so that the last line of the text ends at the bottom of the area */
			short text_bottom = bounds.bottom;
			bounds.top = (short)(text_bottom - line_spacing * line_count);
			string_handle = *(long *)subtitle;
			if (string_handle && is_ready)
			{
				text[0] = 0;
				color4f color;
				color.alpha = display_text_get_alpha((s_display_text *)subtitle);
				localized_text_copy(*(long *)(scenario + 0x35c), string_handle, text);
				short_rectangle2d shadow_bounds;
				shadow_bounds.left = bounds.left + 1;
				shadow_bounds.right = bounds.right + 1;
				shadow_bounds.top = bounds.top + 2;
				shadow_bounds.bottom = (short)(text_bottom + 2);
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

void interface_rectangle_fill(short_rectangle2d const *bounds, dword color);
bool window_manager_has_any_screen(void);
color3f *unpack_color3f(dword pixel, color3f *color);
void text_set_shadow_color(color4f const *color);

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
static __forceinline long real_to_long(real value);

// Draws the letterbox bars, the titles that are showing, with their fade, and the subtitle. The bars are left
// out while a window has a menu screen. A title that waits to appear has negative ticks and is transparent.
// @retail 0x13c780
void cutscene_draw_overlay(void)
{
	byte *cutscene = (byte *)g_cutscene_globals;
	if (cutscene)
	{
		if (*(real *)cutscene > 0.0f && !window_manager_has_any_screen())
		{
			dword bar_color = (dword)(real_to_long(*(real *)cutscene * 255.0f) < 0 ? 0 :
				real_to_long(*(real *)cutscene * 255.0f) > 255 ? 255 : real_to_long(*(real *)cutscene * 255.0f)) << 24;
			short_rectangle2d screen, top_bar, bottom_bar;
			cutscene_letterbox_get_rectangles(&screen, &top_bar, &bottom_bar);
			interface_rectangle_fill(&top_bar, bar_color);
			interface_rectangle_fill(&bottom_bar, bar_color);
		}
		for (long slot_index = 0; slot_index < 4; slot_index++)
		{
			cutscene = (byte *)g_cutscene_globals;
			/* the index of the title in the scenario, then the ticks it has been shown */
			short *title_state = (short *)(cutscene + 8 + slot_index * 4);
			if (title_state[0] != NONE)
			{
				byte *scenario = (byte *)g_scenario;
				s_cutscene_title_definition *title = &(*(s_cutscene_title_definition **)(scenario + 0x1f4))[title_state[0]];
				long string_list_index = *(long *)(scenario + 0x204);
				if (string_list_index != NONE)
				{
					word text[256];
					text[0] = 0;
					localized_text_copy(string_list_index, title->text_id, text);
					if (text_string_is_ready(text, g_text_draw_state.font))
					{
						real opacity = 1.0f;
						short_rectangle2d const *bounds = &title->text_bounds;
						/* a title with an empty rectangle gets the default one of the HUD settings */
						if (bounds->right == bounds->left || bounds->bottom == bounds->top)
							bounds = (short_rectangle2d *)((byte *)g_hud_tag_settings + 0x29c);
						real seconds_shown = title_state[1] * g_game_time_globals->rate;
						if (title->fade_in_time > seconds_shown)
							opacity = seconds_shown / title->fade_in_time;
						else if (seconds_shown > title->fade_out_start_time)
							opacity = 1.0f - (seconds_shown - title->fade_out_start_time) / title->fade_out_time;
						if (0.0f > opacity) opacity = 0.0f;
						else if (opacity > 1.0f) opacity = 1.0f;
						color4f text_color, shadow_color;
						unpack_color3f(title->foreground_tint, (color3f *)&text_color.red);
						/* pure white is dimmed to 0.8 */
						if (fabs(text_color.red - 1.0f) < 0.0001f && fabs(text_color.green - 1.0f) < 0.0001f && fabs(text_color.blue - 1.0f) < 0.0001f)
						{
							if (text_color.red > 0.8f) text_color.red = 0.8f;
							if (text_color.green > 0.8f) text_color.green = 0.8f;
							if (text_color.blue > 0.8f) text_color.blue = 0.8f;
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
						g_text_draw_state.flags = 1;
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
