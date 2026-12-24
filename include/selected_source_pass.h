#ifndef SELECTED_SOURCE_PASS_H
#define SELECTED_SOURCE_PASS_H

/* The start of a render mode's pass (render_mode_begin_pass). Retail keeps render_mode_begin_pass for the
   passes it calls and expands the same body, with the mode's table entry folded, for the others
   (render_view_passes, light_render_marked_object_shadows, light_render, first_person_geometry_draw,
   transparent_objects_render, overlay_object_render). */

#include "base_definitions.h"
#include "render_source_storage.h"
#include "render_view_storage.h"
#include "render_modes_storage.h"
#include "timed_effect.h"

extern byte g_transparent_objects_rendering, g_first_person_rendering;
extern bool g_bloom_mask_drawn;
extern long g_render_active_mode, g_render_mode_target, g_render_main_target_index;
extern void *g_render_active_mode_group;
extern s_record_sources *g_render_active_mode_sources;
extern bool g_render_pass_before_lights_enabled, g_render_pass_after_lights_enabled, g_render_glow_pass_enabled;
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
    long group = g_render_mode_pass_table[mode].group;
    s_render_mode_pass const *settings = &g_render_mode_pass_table[mode];
    s_record_sources *sources = &g_render_source_storage.groups[group];
    if ((1 << mode) & 0xbffdee) enabled = (sources->flags & (1 << mode)) != 0;
    if (enabled)
    {
        switch (mode)
        {
        case 2: enabled = g_render_pass_after_lights_enabled; break;
        case 8: enabled = g_render_pass_before_lights_enabled; break;
        case 17: enabled = g_render_glow_pass_enabled; break;
        }
    }
    if (enabled)
    {
        g_render_active_mode = mode;
        g_render_active_mode_group = (void *)group;
        g_render_active_mode_sources = sources;
        long target = settings->target;
        if (target == NONE)
            target = mode == 10 ? ((bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1) ? 10 : 9) : g_render_main_target_index;
        g_render_mode_target = target;
        surface_select_with_viewport((short)target, 0, true);
        if (settings->clear_flags)
        {
            if (!g_transparent_objects_rendering && !g_first_person_rendering)
                render_target_clear(settings->clear_flags, settings->background_color, settings->clear_depth, settings->clear_stencil);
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
        case 17: g_bloom_mask_drawn = 1; enabled = true; break;
        }
    }
    else g_render_active_mode = 0;
    render_state_set_stencil_mode(mode == 3 || mode == 1);
    return enabled;
}

/* draws a render mode's pass where retail expands render_mode_begin_pass */
PRIVATE __forceinline void draw_render_mode(long mode)
{
    if (render_mode_begin(mode)) { render_mode_draw_queue(); render_mode_end(); }
}

#endif
