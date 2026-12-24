#ifndef SELECTED_SOURCE_PASS_H
#define SELECTED_SOURCE_PASS_H

/* The start of a render mode's pass (0x44370). Retail keeps 0x44370 for the passes it calls and expands the same body,
   with the mode's table entry folded, for the others (0x2bcd0, 0x30ed0, 0x31170, 0x3fdf0, 0x41cc0, 0x423c0). */

#include "base_definitions.h"
#include "render_source_storage.h"
#include "render_view_storage.h"
#include "render_modes_storage.h"
#include "timed_effect.h"

extern byte g_485a75, g_485a76;
extern bool g_485a74;
extern long g_467130, g_4858b4, g_4858b8;
extern void *g_467134;
extern s_record_sources *g_467138;
extern bool g_4ba022, g_4ba023, g_4ba024;
void surface_select_with_viewport(short index, short element, bool use_depth);
void __stdcall render_target_clear(dword flags, dword color, real depth, byte stencil);
void render_state_set_stipple_mode(short mode);
void render_state_set_stencil_mode(short mode);
void render_mode_draw_queue();
void render_mode_end();
void shadow_map_states_begin();
void shadow_compare_states_begin();

PRIVATE __forceinline bool render_mode_begin(long mode)
{
    bool enabled = true;
    long group = g_43fa1c[mode].group;
    s_render_mode_pass const *settings = &g_43fa1c[mode];
    s_record_sources *sources = &g_render_source_storage.groups[group];
    if ((1 << mode) & 0xbffdee) enabled = (sources->flags & (1 << mode)) != 0;
    if (enabled)
    {
        switch (mode)
        {
        case 2: enabled = g_4ba023; break;
        case 8: enabled = g_4ba022; break;
        case 17: enabled = g_4ba024; break;
        }
    }
    if (enabled)
    {
        g_467130 = mode;
        g_467134 = (void *)group;
        g_467138 = sources;
        long target = settings->target;
        if (target == NONE)
            target = mode == 10 ? ((bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1) ? 10 : 9) : g_4858b8;
        g_4858b4 = target;
        surface_select_with_viewport((short)target, 0, true);
        if (settings->clear_flags)
        {
            if (!g_485a75 && !g_485a76)
                render_target_clear(settings->clear_flags, settings->field_8_7, settings->clear_depth, settings->clear_stencil);
        }
        else if (mode == 10)
        {
            if ((bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1)) render_target_clear(1, 0xffffff, 0.0f, 0);
            else render_target_clear(0x60, 0, 1.0f, 0);
        }
        bool cull = g_frame_parameters.mode < 4 || g_frame_parameters.mode > 7;
        if (cull) render_state_set_stipple_mode(settings->cull_mode);
        else render_state_set_stipple_mode(0);
        switch (mode)
        {
        case 10: enabled = true; shadow_map_states_begin(); break;
        case 11: enabled = true; shadow_compare_states_begin(); break;
        case 3: case 16: enabled = true; break;
        case 17: g_485a74 = 1; enabled = true; break;
        }
    }
    else g_467130 = 0;
    render_state_set_stencil_mode(mode == 3 || mode == 1);
    return enabled;
}

/* draws a render mode's pass where retail expands 0x44370 */
PRIVATE __forceinline void draw_render_mode(long mode)
{
    if (render_mode_begin(mode)) { render_mode_draw_queue(); render_mode_end(); }
}

#endif
