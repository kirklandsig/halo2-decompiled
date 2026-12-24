#include "base_definitions.h"
#include "real_math_types.h"
#include "render_view_records.h"
#include "globals.h"
#include "font_loading.h"
// @flags /O2 /arch:SSE /Gr
struct short_rectangle2d;
void text_draw_string(short_rectangle2d const *bounds, word const *text, void const *clip, void const *position, long line_gap, real scale, long color, void const *shadow);

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
struct s_display_text;
real display_text_get_alpha(s_display_text const *arg_1);
bool cutscene_subtitles_are_wanted(void);
void cutscene_letterbox_get_rectangles(short_rectangle2d *arg_2, short_rectangle2d *arg_3, short_rectangle2d *arg_1);
void text_style_reset(void);
void localized_text_copy(long arg_1, long arg_2, word *arg_3);
bool text_string_is_ready(word const *arg_1, long arg_2);
void text_measure_string(word const *arg_1, short_rectangle2d const *arg_2, short_rectangle2d *arg_3, short_rectangle2d *arg_4, real arg_5);
void text_set_color(color4f const *arg_1);

long font_table_entry_line_spacing(long font);

// Draws the subtitle at the bottom of the screen with a dark copy behind it, if a player wants it.
// @retail 0x13cf00
void cutscene_draw_subtitle(void)
{
	if (cutscene_subtitles_are_wanted())
	{
		byte *local_1 = (byte *)g_scenario;
		long local_2 = 0;
		long local_4 = font_table_entry_line_spacing(9);
		text_style_reset();
		font_get(g_font_index_table[9]);
		g_text_draw_state.font = 9;
		g_text_draw_state.style = NONE;
		g_text_draw_state.justification = 2;
		g_text_draw_state.flags = 1;
		if (local_1 && *(long *)(local_1 + 0x35c) != NONE)
		{
			byte *local_5 = (byte *)g_cutscene_globals + 0x18;
			short_rectangle2d local_6, local_7, local_8;
			cutscene_letterbox_get_rectangles(&local_6, &local_7, &local_8);
			if (local_6.left <= 48)
				local_6.left = 48;
			if (local_6.right > 592)
				local_6.right = 592;
			if (local_6.top <= 36)
				local_6.top = 36;
			if (local_6.bottom > 444)
				local_6.bottom = 444;
			long local_9 = *(long *)local_5;
			bool local_10 = false;
			word local_11[256];
			if (local_9)
			{
				local_11[0] = 0;
				localized_text_copy(*(long *)(local_1 + 0x35c), local_9, local_11);
				local_10 = text_string_is_ready(local_11, g_text_draw_state.font);
				if (local_10)
				{
					short_rectangle2d local_14, local_15;
					text_measure_string(local_11, &local_6, &local_14, &local_15, 1.0f);
					local_2 = (local_15.bottom - local_6.top) / local_4;
				}
			}
			short local_12 = local_6.bottom;
			local_6.top = (short)(local_12 - local_4 * local_2);
			local_9 = *(long *)local_5;
			if (local_9 && local_10)
			{
				local_11[0] = 0;
				color4f local_13;
				local_13.alpha = display_text_get_alpha((s_display_text *)local_5);
				localized_text_copy(*(long *)(local_1 + 0x35c), local_9, local_11);
				short_rectangle2d local_16;
				local_16.left = local_6.left + 1;
				local_16.right = local_6.right + 1;
				local_16.top = local_6.top + 2;
				local_16.bottom = (short)(local_12 + 2);
				local_13.red = 0.0f;
				local_13.green = 0.0f;
				local_13.blue = 0.0f;
				text_set_color(&local_13);
				text_draw_string(&local_16, (word const *)local_11, NULL, NULL, 0, 1.0f, 0, NULL);
				local_13.red = 0.76078433f;
				local_13.green = 0.92941177f;
				local_13.blue = 1.0f;
				text_set_color(&local_13);
				text_draw_string(&local_6, (word const *)local_11, NULL, NULL, 0, 1.0f, 0, NULL);
			}
		}
	}
}

void interface_rectangle_fill(short_rectangle2d const *arg_1, dword arg_2);
bool window_manager_has_any_screen(void);
color3f *unpack_color3f(dword arg_1, color3f *arg_2);
void text_set_shadow_color(color4f const *arg_1);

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

// Draws the letterbox bars, the titles that are showing, with their fade, and the subtitle.
// @retail 0x13c780
void cutscene_draw_overlay(void)
{
	byte *local_1 = (byte *)g_cutscene_globals;
	if (local_1)
	{
		if (*(real *)local_1 > 0.0f && !window_manager_has_any_screen())
		{
			dword local_2 = (dword)(real_to_long(*(real *)local_1 * 255.0f) < 0 ? 0 :
				real_to_long(*(real *)local_1 * 255.0f) > 255 ? 255 : real_to_long(*(real *)local_1 * 255.0f)) << 24;
			short_rectangle2d local_3, local_4, local_5;
			cutscene_letterbox_get_rectangles(&local_3, &local_4, &local_5);
			interface_rectangle_fill(&local_4, local_2);
			interface_rectangle_fill(&local_5, local_2);
		}
		for (long local_6 = 0; local_6 < 4; local_6++)
		{
			local_1 = (byte *)g_cutscene_globals;
			short *local_7 = (short *)(local_1 + 8 + local_6 * 4);
			if (local_7[0] != NONE)
			{
				byte *local_8 = (byte *)g_scenario;
				s_cutscene_title_definition *local_9 = &(*(s_cutscene_title_definition **)(local_8 + 0x1f4))[local_7[0]];
				long local_10 = *(long *)(local_8 + 0x204);
				if (local_10 != NONE)
				{
					word local_11[256];
					local_11[0] = 0;
					localized_text_copy(local_10, local_9->text_id, local_11);
					if (text_string_is_ready(local_11, g_text_draw_state.font))
					{
						real local_13 = 1.0f;
						short_rectangle2d const *local_12 = &local_9->text_bounds;
						if (local_12->right == local_12->left || local_12->bottom == local_12->top)
							local_12 = (short_rectangle2d *)((byte *)g_hud_tag_settings + 0x29c);
						real local_14 = local_7[1] * g_game_time_globals->rate;
						if (local_9->fade_in_time > local_14)
							local_13 = local_14 / local_9->fade_in_time;
						else if (local_14 > local_9->fade_out_start_time)
							local_13 = 1.0f - (local_14 - local_9->fade_out_start_time) / local_9->fade_out_time;
						if (0.0f > local_13) local_13 = 0.0f;
						else if (local_13 > 1.0f) local_13 = 1.0f;
						color4f local_15, local_16;
						unpack_color3f(local_9->foreground_tint, (color3f *)&local_15.red);
						if (fabs(local_15.red - 1.0f) < 0.0001f && fabs(local_15.green - 1.0f) < 0.0001f && fabs(local_15.blue - 1.0f) < 0.0001f)
						{
							if (local_15.red > 0.8f) local_15.red = 0.8f;
							if (local_15.green > 0.8f) local_15.green = 0.8f;
							if (local_15.blue > 0.8f) local_15.blue = 0.8f;
						}
						unpack_color3f(local_9->backdrop_tint, (color3f *)&local_16.red);
						local_15.alpha = local_13;
						local_16.alpha = local_13;
						text_style_reset();
						long local_17 = local_9->font_index;
						font_get(g_font_index_table[local_17]);
						g_text_draw_state.font = local_17;
						long local_18 = local_9->justification;
						g_text_draw_state.style = NONE;
						g_text_draw_state.justification = local_18;
						g_text_draw_state.flags = 1;
						text_set_color(&local_15);
						text_set_shadow_color(&local_16);
						text_draw_string(local_12, (word const *)local_11, NULL, NULL, 0, 1.0f, 0, NULL);
					}
				}
			}
		}
	}
	cutscene_draw_subtitle();
}
