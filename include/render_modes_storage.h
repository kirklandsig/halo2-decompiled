#ifndef RENDER_MODES_STORAGE_H
#define RENDER_MODES_STORAGE_H

/* The table of the render modes, the numbered passes in which the world, its lights and its effects are
   drawn. render_mode_begin (selected_source_pass.h) reads from it how the pass of a mode starts. */

#include "base_definitions.h"

/* target is the render target; NONE stands for the main target, and in mode 10 for a shadow map. With
   clear_flags of 0 nothing is cleared. cull_mode is the mode that render_state_set_stipple_mode gets, and
   group is the render queue the pass draws from. Nothing reads field_14 and unknown20. */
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
