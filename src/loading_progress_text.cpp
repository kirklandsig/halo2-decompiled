// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include <wchar.h>
struct short_rectangle2d;
void text_draw_string(short_rectangle2d const *bounds, word const *text, void const *clip, void const *position, long line_gap, real scale, long color, void const *shadow);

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

// Draws the localized loading label followed by the progress as a whole percentage.
// @retail 0x2233a0
void __stdcall loading_progress_on_frame_draw(real const *arg_0)
{
	real const *const *local_5 = &arg_0;
	long local_4 = (long)(**local_5 * 100.0f);
	color4f local_0 = *g_color_argb_white;
	color4f local_1 = *(color4f const *)g_color_argb_black;
	wchar_t local_2[64];
	c_text_string const *local_6 = (c_text_string const *)local_2;
	short_rect local_3;
	(void)&arg_0;
	local_0.red = 1.0f;
	local_0.green = 1.0f;
	local_0.blue = 1.0f;
	local_1.red = 0.01568627543747425f;
	local_1.green = 0.0235294122248888f;
	local_2[0] = 0;
	local_1.blue = 0.03921568766236305f;
	text_set_style(3, NONE, 2, 0, &local_0, &local_1);
	g_text_draw_state.tab_stop_count = 0;
	wchar_t const *local_7 = loading_text_get();
	wcsncpy((wchar_t *)local_6, local_7, 62);
	local_2[62] = 0;
	ustrnzcatf((wchar_t *)local_6, L" %d%%", local_4);
	local_3 = g_render_display_setup.screen_rectangles.b;
	local_3.v0 += 200;
	text_draw_string(
		(short_rectangle2d const *)&local_3, (word const *)local_6, 0, 0, 0, 1.0f, 0, 0);
}
