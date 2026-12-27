// @flags /O1 /arch:SSE /Gr
/* Draws the text widgets of the HUD layouts: numbers, player names and messages. */

#include "hud_status.h"
#include "hud_widgets.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "real_math_types.h"
#include "render_view_records.h"
#include "globals.h"
#include "new_hud_text_drawing.h"
#include "user_interface_hud_functions.h"
#include "shader_external_vector.h"
#include "interface_draw_inputs.h"
#include "new_hud_widget_layout.h"
#include "text_layout.h"
#include "new_hud_state_and_layouts.h"
#include "shader_pass_parameters.h"
#include "render_device.h"
#include "color_conversion.h"
#include "new_hud_anchors.h"

/* The width and height in pixels of the space in which a text is measured, before it is placed. */
enum { k_text_measure_size = 1000 };

enum
{
	k_hud_text_first_stage_group = 0,
	k_hud_text_first_pass = 0,
	k_hud_text_first_variant = 0
};

// Draws a text widget at its anchor after applying the layout offset and the widget's transform.
// The transform moves the text along the widget's rotated axes. The letters stay upright at their original size.
// Skips the draw while characters are still loading, but leaves the widget's font set.
// @retail 0x22aa16 standard
void __stdcall new_hud_draw_text_widget(long user_index, byte const *status_data, byte const *widget_data,
	real const *input_values)
{
	// The layout passes both records as bytes. new_hud_prepare_widget_text copies the four inputs
	// together as a color4f so HUD functions can read each number by name.
	s_hud_player_status const *status = (s_hud_player_status const *)status_data;
	s_text_widget const *widget = (s_text_widget const *)widget_data;
	/* The original keeps these on the stack; taking the address does that here. */
	(void)&user_index; (void)&status; (void)&widget; (void)&input_values;
	if (widget->text && widget->shader_tag_index != NONE)
	{
		long font = NONE;
		word text[k_hud_message_text_length];

		text[0] = 0;
		new_hud_prepare_widget_text(widget, status,
			(color4f const *)input_values, text, &font);
		// The global black color holds 32 bits of alpha followed by the three RGB components.
		text_set_style(font, NONE, _text_justification_left, 0, g_color_argb_white,
			(color4f const *)g_color_argb_black);
		if (text_string_is_ready(text, g_text_draw_state.font))
		{
			long layout_size = new_hud_get_layout_size(widget->anchor);
			point2f axis_x;
			point2f axis_y;
			point2f origin;
			short_rectangle2d clip;
			short_rectangle2d text_bounds;
			short_rectangle2d line_bounds;

			/* Set the text color and select the widget shader.
			   The three zero indices select the first stage group, its first pass for the widget stage
			   and the first variant of that pass. */
			shader_inputs_mark_light_changed();
			shader_inputs_set_context(0);
			shader_inputs_set_context(&g_new_hud_function_context);
			unpack_color3f(g_hud_tag_settings->message_color, &g_interface_draw_inputs.marker_color);
			shader_pass_set(widget->shader_tag_index, k_hud_text_first_stage_group, k_widget_shader_stage,
				k_hud_text_first_pass, k_hud_text_first_variant, k_widget_shader_scale);
			texture_stages_apply();
			g_text_draw_state.first_line_indent = 0;
			g_text_draw_state.hanging_indent = 0;

			/* The layout offset moves the anchor before the widget's transform applies. */
			axis_x.x = 1.0f;
			axis_x.y = 0.0f;
			axis_y.x = 0.0f;
			axis_y.y = 1.0f;
			new_hud_get_anchor_position(widget->anchor, &origin);
			switch (layout_size)
			{
			case _hud_layout_full_screen:
				origin.x += widget->full_x;
				origin.y += widget->full_y;
				break;
			case _hud_layout_half_screen:
				origin.x += widget->half_x;
				origin.y += widget->half_y;
				break;
			case _hud_layout_quarter_screen:
				origin.x += widget->quarter_x;
				origin.y += widget->quarter_y;
				break;
			}
			new_hud_apply_widget_transform(&widget->transform, &origin, &axis_x, &axis_y);
			origin.x -= g_render_view_storage.camera.left;
			origin.y -= g_render_view_storage.camera.top;

			/* The widget's alignment places the measured text relative to the anchor. */
			clip.left = 0;
			clip.top = 0;
			clip.right = k_text_measure_size;
			clip.bottom = k_text_measure_size;

			text_measure_string(text, &clip, &text_bounds, &line_bounds, 1.0f);
			long width = (short)(text_bounds.right - text_bounds.left);
			long height = (short)(text_bounds.bottom - text_bounds.top);
			text_set_color_unlimited(g_color_argb_white);
			text_set_shadow_color((color4f const *)g_color_argb_black);
			switch (widget->alignment)
			{
			case _hud_text_starts_at_anchor:
				clip.left = (short)origin.x;
				clip.top = (short)origin.y;
				clip.right = (short)(origin.x + width);
				clip.bottom = (short)(origin.y + height);
				break;
			case _hud_text_centered_on_anchor:
				clip.left = (short)(origin.x - (width >> 1));
				clip.top = (short)origin.y;
				clip.right = (short)(origin.x + (width - (width >> 1)));
				clip.bottom = (short)(origin.y + height);
				break;
			case _hud_text_ends_at_anchor:
				clip.left = (short)(origin.x - width);
				clip.top = (short)origin.y;
				clip.right = (short)origin.x;
				clip.bottom = (short)(origin.y + height);
				break;
			}
			// The text buffer holds the characters of a c_text_string in place.
			((c_text_string const *)text)->text_draw_string_keep_states(&clip, 1.0f);
		}
	}
}
