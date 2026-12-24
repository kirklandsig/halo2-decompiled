/* RENDER_MEMORY.H: the frame's render memory (g_render_memory_arena.workspace), 0x27000 bytes handed
   out in dword-rounded pieces, each known by a handle. It is not a global of
   its own: it sits at +8 in the render arena g_render_memory_arena, so a reset of the
   arena's memory is a reset of this one (src/fullscreen_passes.cpp). */

#ifndef RENDER_MEMORY_H
#define RENDER_MEMORY_H

#include "base_definitions.h"

struct s_matrix_workspace
{
    long size;
    byte data[0x27000];
};

struct s_render_memory_arena
{
    byte initialized;
    byte field_01[7];
    s_matrix_workspace workspace;
    long count;
    byte active;
    byte field_27011[3];
    long field_27014;
    long field_27018;
    long field_2701c;
    byte field_27020[0x20];
    long record_count;
    byte records[0x6000];
};

extern s_render_memory_arena g_render_memory_arena;


/* the handle of `bytes` (rounded up to dwords) of the frame's render memory, or
   NONE when it is full */
static inline long render_memory_allocate(long bytes)
{
    long result = NONE;
    long whole_size = bytes;
    long remainder = bytes % 4;
    if (remainder)
        whole_size = bytes - remainder + 4;
    long size = g_render_memory_arena.workspace.size + whole_size;
    if (size <= 0x27000)
    {
        result = g_render_memory_arena.workspace.size & 0x0fffffff;
        g_render_memory_arena.workspace.size = size;
    }
    return result;
}

/* whether `handle` names a piece of the frame's render memory */
static inline bool render_memory_handle_valid(long handle)
{
    return handle != NONE && (handle & 0x80000000) == 0;
}

#endif
