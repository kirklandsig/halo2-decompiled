#ifndef SELECTED_SOURCE_PASS_H
#define SELECTED_SOURCE_PASS_H

/* The start of a render mode's pass (0x44370). Retail keeps 0x44370 for the passes it calls and expands the same body,
   with the mode's table entry folded, for the others (0x2bcd0, 0x30ed0, 0x31170, 0x3fdf0, 0x41cc0, 0x423c0). */

#include "unknown_11c920.h"
#include "render_source_storage.h"
#include "render_modes_storage.h"
#include "timed_effect.h"

extern byte g_485a75, g_485a76;
extern bool g_485a74;
extern dword g_4ba014;
extern long g_467130, g_4858b4, g_4858b8;
extern void *g_467134;
extern s_record_sources *g_467138;
extern bool g_4ba022, g_4ba023, g_4ba024;
void function_14bc0(short index, short element, bool use_depth);
void __stdcall function_14b60(dword flags, dword color, real depth, byte stencil);
void function_15680(short mode);
void function_15370(short mode);
void function_44550();
void function_445d0();
void function_0495e0();
void function_0496f0();

/* the frame modes that draw every face */
PRIVATE inline bool frame_mode_culling_disabled(void)
{
    return g_485898 >= 4 && g_485898 <= 7;
}

PRIVATE __forceinline bool render_mode_begin(long mode)
{
    bool enabled = true;
    long group = g_43fa1c[mode].group;
    s_render_mode_44370 const *settings = &g_43fa1c[mode];
    s_record_sources *sources = &g_4c1a48[group];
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
            target = mode == 10 ? ((bool)((g_4ba014 >> 4) & 1) && !(bool)((g_4ba014 >> 5) & 1) ? 10 : 9) : g_4858b8;
        g_4858b4 = target;
        function_14bc0((short)target, 0, true);
        if (settings->clear_flags)
        {
            if (!g_485a75 && !g_485a76)
                function_14b60(settings->clear_flags, settings->field_8_7, settings->clear_depth, settings->clear_stencil);
        }
        else if (mode == 10)
        {
            if ((bool)((g_4ba014 >> 4) & 1) && !(bool)((g_4ba014 >> 5) & 1)) function_14b60(1, 0xffffff, 0.0f, 0);
            else function_14b60(0x60, 0, 1.0f, 0);
        }
        if (!frame_mode_culling_disabled()) function_15680(settings->cull_mode);
        else function_15680(0);
        switch (mode)
        {
        case 10: enabled = true; function_0495e0(); break;
        case 11: enabled = true; function_0496f0(); break;
        case 3: case 16: enabled = true; break;
        case 17: g_485a74 = 1; enabled = true; break;
        }
    }
    else g_467130 = 0;
    function_15370(mode == 3 || mode == 1);
    return enabled;
}

/* draws a render mode's pass where retail expands 0x44370 */
PRIVATE __forceinline void draw_render_mode(long mode)
{
    if (render_mode_begin(mode)) { function_44550(); function_445d0(); }
}

#endif
