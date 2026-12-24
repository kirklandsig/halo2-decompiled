// @flags /O2 /arch:SSE /Gr
// The loading screen shows a localized label and a whole percentage in white with a dark shadow.

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <wchar.h>
struct short_rectangle2d;
void text_draw_string(short_rectangle2d const *bounds, word const *text, void const *clip, void const *position, long line_gap, real scale, long color, void const *shadow);

// The edges are top, left, bottom and right, in that order.
struct short_rect
{
	short v0, v1, v2, v3;
};

struct short_rect_pair
{
	short_rect a, b;
};

struct s_default_color_view;
struct short_rectangle2d;
extern s_default_color_view *g_color_argb_black;
struct s_display_setup
{
    byte flag;
    short_rect_pair screen_rectangles;
};
extern s_display_setup g_render_display_setup;

class c_text_string
{
public:
	void text_draw_string_keep_states(short_rectangle2d const *, real) const;
};

void text_set_style(long, long, long, dword, color4f const *, color4f const *);
wchar_t const *loading_text_get(void);
wchar_t *ustrnzcatf(wchar_t *, wchar_t const *, ...);

// The callback receives the fraction copied, from 0 to 1. It drops fractional percentage points
// and centers the line horizontally in a rectangle starting 200 pixels below the top of the safe area.
// @retail 0x2233a0
void __stdcall loading_progress_on_frame_draw(real const *progress)
{
	// The extra reference to progress matches the original's code.
	real const *const *progress_argument = &progress;
	long percent = (long)(**progress_argument * 100.0f);
	color4f text_color = *g_color_argb_white;
	color4f shadow_color = *(color4f const *)g_color_argb_black;
	wchar_t line_buffer[64];
	c_text_string const *progress_text = (c_text_string const *)line_buffer;
	short_rect bounds;
	(void)&progress;
	text_color.red = 1.0f;
	text_color.green = 1.0f;
	text_color.blue = 1.0f;
	shadow_color.red = 0.01568627543747425f;
	shadow_color.green = 0.0235294122248888f;
	line_buffer[0] = 0;
	shadow_color.blue = 0.03921568766236305f;
	text_set_style(3, NONE, 2, 0, &text_color, &shadow_color);
	g_text_draw_state.tab_stop_count = 0;
	wchar_t const *label = loading_text_get();
	wcsncpy((wchar_t *)progress_text, label, 62);
	line_buffer[62] = 0;
	ustrnzcatf((wchar_t *)progress_text, L" %d%%", percent);
	bounds = g_render_display_setup.screen_rectangles.b;
	bounds.v0 += 200;
	text_draw_string(
		(short_rectangle2d const *)&bounds, (word const *)progress_text, 0, 0, 0, 1.0f, 0, 0);
}
