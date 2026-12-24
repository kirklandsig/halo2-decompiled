// @flags /O2 /Ob1 /arch:SSE /Gr
/* FOG_SHEETS.CPP: sets the two pass flags and runs their passes.

The file is built /Ob1. Retail keeps this body out of line at both of its
sites (the `call 0x25dc0` at 0x2c156 and 0x2c1cb in 0x2bcd0), where the same
142 bytes in an /Ob2 file are expanded at the second, whose first flag is a
constant false. */

#include "render_state_cache.h"
#include "frame_storage.h"
#include <xtl.h>

typedef bool (__stdcall *t_34770_begin)(long);
typedef bool (__stdcall *t_34770_vertex)(long, real const *, real const *, real *, long);
typedef void (__stdcall *t_34770_end)(long);
void screen_quad_draw(t_34770_begin begin, real const *bounds, t_34770_vertex vertex, t_34770_end end, long user);
bool __stdcall fog_sheets_blend_begin(void *context);
bool __stdcall fog_sheets_blend_vertex(long mode, real const *bounds, real const *t, real *out, long unused);
bool __stdcall fog_sheets_depth_begin(void *context);
bool __stdcall fog_sheets_depth_vertex(long mode, real const *bounds, real const *t, real *out, long unused);
bool __stdcall fog_sheets_composite_begin(void *context);
bool __stdcall fog_sheets_composite_vertex(long mode, real const *bounds, real const *t, real *out, long unused);
extern byte g_fog_sheets_blend_requested, g_fog_sheets_draw_to_screen;
#if !GAME_BUILD // an entry of the render state table in the whole game (render_state_cache.h)
extern dword g_render_state_depth_clip_control;
#endif

// Draws the drifting fog sheets: blends them and cuts them by depth, or puts the saved ones on the screen.
// @retail 0x25dc0
void fog_sheets_draw(bool first, bool second)
{
    if (g_frame_storage.tag_index != NONE && g_frame_storage.tag_index != 0 && g_frame_storage.maximum_sheet_amount > 0.0f)
    {
        g_fog_sheets_blend_requested = first;
        g_fog_sheets_draw_to_screen = second;
        if (first)
        {
            screen_quad_draw((t_34770_begin)fog_sheets_blend_begin, NULL, fog_sheets_blend_vertex, NULL, 0);
            screen_quad_draw((t_34770_begin)fog_sheets_depth_begin, NULL, fog_sheets_depth_vertex, NULL, 0);
        }
        else if (second)
            screen_quad_draw((t_34770_begin)fog_sheets_composite_begin, NULL, fog_sheets_composite_vertex, NULL, 0);
    }
    g_render_state_depth_clip_control = 0;
    D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
}
