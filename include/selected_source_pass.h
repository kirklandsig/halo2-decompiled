/* Each render pass draws from the queue for the view, a light or its shadow casters.
   The pass settings select the target and tell the renderer what to clear before drawing. */

#ifndef SELECTED_SOURCE_PASS_H
#define SELECTED_SOURCE_PASS_H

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

/* render_mode_begin_pass and the passes drawn inline share this setup. A false result skips
   the draw and render_mode_end, but the stencil setting still follows the requested mode. */
PRIVATE __forceinline bool render_mode_begin(long mode)
{
    bool enabled = true;
    long group = g_render_mode_pass_table[mode].group;
    s_render_mode_pass const *settings = &g_render_mode_pass_table[mode];
    s_record_sources *sources = &g_render_source_storage.groups[group];
    /* For each mode in the mask, at least one queued source must request that mode. */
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
        /* NONE selects the main target except in shadow mode 10. View flag bit 4 without
           bit 5 selects the small map for one object (target 10). Other shadows use target 9. */
        if (target == NONE)
            target = mode == 10 ? ((bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1) ? 10 : 9) : g_render_main_target_index;
        g_render_mode_target = target;
        surface_select_with_viewport((short)target, 0, true);
        if (settings->clear_flags)
        {
            /* Transparent objects and first-person geometry reuse the contents of the target. */
            if (!g_transparent_objects_rendering && !g_first_person_rendering)
                render_target_clear(settings->clear_flags, settings->background_color, settings->clear_depth, settings->clear_stencil);
        }
        else if (mode == 10)
        {
            /* The small shadow map clears to white. The other map clears depth and stencil. */
            if ((bool)((g_render_view_storage.flags >> 4) & 1) && !(bool)((g_render_view_storage.flags >> 5) & 1)) render_target_clear(1, 0xffffff, 0.0f, 0);
            else render_target_clear(0x60, 0, 1.0f, 0);
        }
        /* Frame modes 4 through 7 suppress the pass's stipple setting. */
        bool cull = g_frame_parameters.mode < 4 || g_frame_parameters.mode > 7;
        if (cull) render_state_set_stipple_mode(settings->cull_mode);
        else render_state_set_stipple_mode(0);
        /* The repeated assignments to enabled match the original's code. */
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

/* For a fixed mode the original inlines the pass with the values from its table entry.
   The view, lights, shadows, first-person geometry, transparent objects and overlays use this form. */
PRIVATE __forceinline void draw_render_mode(long mode)
{
    if (render_mode_begin(mode)) { render_mode_draw_queue(); render_mode_end(); }
}

#endif
