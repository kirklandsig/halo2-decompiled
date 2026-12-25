#ifndef RENDER_MODES_STORAGE_H
#define RENDER_MODES_STORAGE_H

/* The table of the render modes, the numbered passes in which the world, its lights and its effects are
   drawn. render_mode_begin (selected_source_pass.h) reads from it how the pass of a mode starts. */

#include "base_definitions.h"
#include "layout_checks.h"

/* A target of NONE selects the main target except in mode 10, which selects a shadow map.
   Zero clear_flags skip clearing except in mode 10, which clears according to the shadow map.
   The group selects the render queue. The stipple_mode field supplies render_state_set_stipple_mode.
   The pass setup leaves field_14 and unknown20 unused. */
struct s_render_mode_pass
{
    long target;
    dword clear_flags, background_color;
    real clear_depth;
    byte clear_stencil;
    long field_14;
    short stipple_mode, unknown1a;
    long group, unknown20;
};

/* Modes 3, 5 and 6 draw lightmaps, light transfer and water, 10 and 11 draw shadow casters and receivers, 12 and 13 add light colors, 15 draws transparency, 16 fog, 17 the bloom mask, 18 transparent objects, 19 their fog overlay and 21 the object overlay. */
extern s_render_mode_pass const g_render_mode_pass_table[25];
CHECK_SIZE(s_render_mode_pass, 0x24);

#endif
