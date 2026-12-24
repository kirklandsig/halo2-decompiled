// @flags /O1 /arch:SSE /Gr
/* Draws the text widgets of the HUD layouts: numbers, player names and messages. */

#include "base_definitions.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "render_view_records.h"
#include "globals.h"

struct s_text_widget;
struct s_text_widget_state;
struct s_widget_transform_block;
struct s_interface_function_context;
struct s_default_color_view;
extern s_interface_function_context g_new_hud_function_context;
extern s_default_color_view *g_color_argb_black;
struct s_shader_player_values;
extern s_shader_player_values g_interface_draw_inputs;
class c_text_string
{
public:
	void text_draw_string_keep_states(short_rectangle2d const *, real) const;
};
void new_hud_prepare_widget_text(s_text_widget const *, s_text_widget_state const *, color4f const *, word *, long *);
void text_set_style(long, long, long, dword, color4f const *, color4f const *);
bool text_string_is_ready(word const *, long);
long new_hud_get_layout_size(long);
void shader_inputs_mark_light_changed(void);
void shader_inputs_set_context(void *);
void shader_pass_set(long, long, long, long, long, real);
void texture_stages_apply(void);
color3f *unpack_color3f(dword, color3f *);
void new_hud_get_anchor_position(long, point2f *);
void new_hud_apply_widget_transform(s_widget_transform_block const *, point2f *, point2f *, point2f *);
void text_measure_string(word const *, short_rectangle2d const *, short_rectangle2d *, short_rectangle2d *, real);
void text_set_color_unlimited(color4f const *);
void text_set_shadow_color(color4f const *);

// Draws a text widget at its anchor, moved by the offset for the layout size and by the widget's functions.
// The word at +0x2c aligns the text: 0 starts at that point, 1 is centered on it, 2 ends there.
// @retail 0x22aa16 standard
void __stdcall new_hud_draw_text_widget(long user_index, byte const *status, byte const *widget, real const *input_values)
{
	/* Written this way to match the original's code. */
	(void)&user_index; (void)&status; (void)&widget; (void)&input_values;
	if (*(long const *)(widget + 0x28) && *(long const *)(widget + 0x24) != NONE)
	{
		long string_index = NONE;
		word text[256];

		text[0] = 0;
		new_hud_prepare_widget_text((s_text_widget const *)widget, (s_text_widget_state const *)status,
			(color4f const *)input_values, text, &string_index);
		text_set_style(string_index, NONE, 0, 0, g_color_argb_white, (color4f const *)g_color_argb_black);
		if (text_string_is_ready(text, g_text_draw_state.font))
		{
			long layout_size = new_hud_get_layout_size(*(word const *)(widget + 0x1c));
			point2f forward;
			point2f up;
			point2f origin;
			short_rectangle2d clip;
			short_rectangle2d text_bounds;
			short_rectangle2d placed_bounds;

			shader_inputs_mark_light_changed();
			shader_inputs_set_context(0);
			shader_inputs_set_context(&g_new_hud_function_context);
			unpack_color3f(*(dword const *)((byte const *)g_hud_tag_settings + 0xa4), (color3f *)&g_interface_draw_inputs);
			shader_pass_set(*(long const *)(widget + 0x24), 0, 1, 0, 0, 100.0f);
			texture_stages_apply();
			g_text_draw_state.first_line_indent = 0;
			g_text_draw_state.hanging_indent = 0;

			forward.x = 1.0f;
			forward.y = 0.0f;
			up.x = 0.0f;
			up.y = 1.0f;
			new_hud_get_anchor_position(*(word const *)(widget + 0x1c), &origin);
			switch (layout_size)
			{
			case 0:
				origin.x += *(short const *)(widget + 0x40);
				origin.y += *(short const *)(widget + 0x42);
				break;
			case 1:
				origin.x += *(short const *)(widget + 0x44);
				origin.y += *(short const *)(widget + 0x46);
				break;
			case 2:
				origin.x += *(short const *)(widget + 0x48);
				origin.y += *(short const *)(widget + 0x4a);
				break;
			}
			new_hud_apply_widget_transform((s_widget_transform_block const *)(widget + 0x4c), &origin, &forward, &up);
			origin.x -= g_render_view_storage.camera.left;
			origin.y -= g_render_view_storage.camera.top;
			clip.left = 0;
			clip.top = 0;
			clip.right = 1000;
			clip.bottom = 1000;

			text_measure_string(text, &clip, &text_bounds, &placed_bounds, 1.0f);
			long width = (short)(text_bounds.right - text_bounds.left);
			long height = (short)(text_bounds.bottom - text_bounds.top);
			text_set_color_unlimited(g_color_argb_white);
			text_set_shadow_color((color4f const *)g_color_argb_black);
			switch (*(word const *)(widget + 0x2c))
			{
			case 0:
				clip.left = (short)origin.x;
				clip.top = (short)origin.y;
				clip.right = (short)(origin.x + width);
				clip.bottom = (short)(origin.y + height);
				break;
			case 1:
				clip.left = (short)(origin.x - (width >> 1));
				clip.top = (short)origin.y;
				clip.right = (short)(origin.x + (width - (width >> 1)));
				clip.bottom = (short)(origin.y + height);
				break;
			case 2:
				clip.left = (short)(origin.x - width);
				clip.top = (short)origin.y;
				clip.right = (short)origin.x;
				clip.bottom = (short)(origin.y + height);
				break;
			}
			((c_text_string const *)text)->text_draw_string_keep_states(&clip, 1.0f);
		}
	}
}
