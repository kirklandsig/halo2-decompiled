// @flags /O2 /Ob1 /arch:SSE /Gr
/* Draws the drifting sheets of fog (fog textures) over a view: chooses which of their full screen passes run.
   fullscreen_passes.cpp has the passes. */

#include "render_state_cache.h"
#include "frame_storage.h"
#include <xtl.h>
#include "fog_sheets.h"
#include "fullscreen_passes.h"

typedef bool (__stdcall *t_screen_quad_begin)(long user);
typedef bool (__stdcall *t_screen_quad_vertex)(long mode, real const *bounds, real const *corner, real *attribute, long user);
typedef void (__stdcall *t_screen_quad_end)(long user);
void screen_quad_draw(t_screen_quad_begin begin, real const *bounds, t_screen_quad_vertex vertex, t_screen_quad_end end, long user);
extern byte g_fog_sheets_blend_requested, g_fog_sheets_draw_to_screen;

// Builds fog sheets clipped against scene depth or composites saved sheets onto the screen.
// The build passes can draw straight to the screen or save the coverage for a composite after transparent objects.
// Always resets depth clipping, even when nothing is drawn.
// fog_sheets_depth_begin reads g_fog_sheets_draw_to_screen. Nothing reads g_fog_sheets_blend_requested.
// @retail 0x25dc0
void fog_sheets_draw(bool build_sheets, bool composite_to_screen)
{
	if (g_frame_storage.sheets_tag_index != NONE && g_frame_storage.sheets_tag_index != 0 && g_frame_storage.maximum_sheet_amount > 0.0f)
	{
		g_fog_sheets_blend_requested = build_sheets;
		g_fog_sheets_draw_to_screen = composite_to_screen;
		if (build_sheets)
		{
			screen_quad_draw((t_screen_quad_begin)fog_sheets_blend_begin, NULL, fog_sheets_blend_vertex, NULL, 0);
			screen_quad_draw((t_screen_quad_begin)fog_sheets_depth_begin, NULL, fog_sheets_depth_vertex, NULL, 0);
		}
		else if (composite_to_screen)
			screen_quad_draw((t_screen_quad_begin)fog_sheets_composite_begin, NULL, fog_sheets_composite_vertex, NULL, 0);
	}
	g_render_state_cache[_render_state_depth_clip_control] = _depth_clip_control_default;
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, _depth_clip_control_default);
}
