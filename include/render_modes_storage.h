#ifndef RENDER_MODES_STORAGE_H
#define RENDER_MODES_STORAGE_H

/* The table of the render modes, the numbered passes in which the world, its lights and its effects are
   drawn. render_mode_begin (selected_source_pass.h) reads from it how the pass of a mode starts. */

#include "base_definitions.h"

/* A target of NONE selects the main target except in mode 10, which selects a shadow map.
   Zero clear_flags skip clearing except in mode 10, which clears according to the shadow map.
   The group selects the render queue. The cull_mode field supplies render_state_set_stipple_mode.
   The pass setup leaves field_14 and unknown20 unused. */
struct s_render_mode_pass
{
    long target;
    dword clear_flags, background_color;
    real clear_depth;
    byte clear_stencil;
    long field_14;
    short cull_mode, unknown1a;
    long group, unknown20;
};

extern s_render_mode_pass const g_render_mode_pass_table[25];
typedef char assert_render_mode_size[(sizeof(s_render_mode_pass) == 0x24) ? 1 : -1];

#endif
