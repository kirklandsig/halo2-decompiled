// @flags /O2 /arch:SSE /Gr
// The loading screen shows a localized label and a whole percentage in white with a dark shadow.

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <wchar.h>
#include "loading_progress_text.h"
#include "render_device.h"
#include "shader_external_vector.h"
#include "shader_pass_parameters.h"
#include "text_layout.h"
#include "loading_text.h"
#include "camera_storage.h"

/* A c_text_string pointer points to the first wide character of the string. */
class c_text_string;

#define k_loading_shadow_red 0.015686275f
#define k_loading_shadow_green 0.023529412f
#define k_loading_shadow_blue 0.039215688f

enum
{
	k_loading_font = 3,
	k_loading_buffer_capacity = k_loading_line_length + 2,
	k_loading_line_top = 200 /* in pixels below the top of the safe area */
};

// Draws the loading label and the reported copy progress as a whole percentage, centered horizontally.
// Drops fractional percentage points. The map copier reports 1 during cleanup, so the screen can show
// 100 percent even after a failed or canceled copy.
// @retail 0x2233a0
void __stdcall loading_progress_on_frame_draw(real const *progress)
{
	// The extra reference to progress matches the original's code.
	real const *const *progress_argument = &progress;
	long percent = (long)(**progress_argument * 100.0f);
	color4f text_color = *g_color_argb_white;
	color4f shadow_color = *(color4f const *)g_color_argb_black;
	wchar_t line_buffer[k_loading_buffer_capacity];
	c_text_string const *progress_text = (c_text_string const *)line_buffer;
	short_rectangle2d bounds;
	(void)&progress;
	text_color.red = 1.0f;
	text_color.green = 1.0f;
	text_color.blue = 1.0f;
	shadow_color.red = k_loading_shadow_red;
	shadow_color.green = k_loading_shadow_green;
	line_buffer[0] = 0;
	shadow_color.blue = k_loading_shadow_blue;
	text_set_style(k_loading_font, NONE, _text_justification_center, 0, &text_color, &shadow_color);
	g_text_draw_state.tab_stop_count = 0;

	wchar_t const *label = loading_text_get();
	wcsncpy((wchar_t *)progress_text, label, k_loading_line_length);
	line_buffer[k_loading_line_length] = 0;
	ustrnzcatf((wchar_t *)progress_text, L" %d%%", percent);

	bounds = g_render_display_setup.screen_rectangles.safe_area;
	bounds.top += k_loading_line_top;
	text_draw_string(
		(short_rectangle2d const *)&bounds, (word const *)progress_text, NULL, NULL, 0, 1.0f, 0, NULL);
}
