#ifndef RENDER_MODES_STORAGE_H
#define RENDER_MODES_STORAGE_H

#include "base_definitions.h"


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
