/* The render memory of a frame (g_render_memory_arena.workspace): 0x27000 bytes that are handed out in
   pieces, each known by a handle. No piece is ever given back alone: draw_all_views empties the whole memory
   at the start of each frame. */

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

/* Takes bytes, rounded up to a multiple of 4, from the frame's render memory. The handle is the offset of the
   piece in workspace.data, or NONE when there is not enough room. */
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

/* Tells whether a handle names a piece of the render memory: it is not NONE and its highest bit is clear. */
static inline bool render_memory_handle_valid(long handle)
{
    return handle != NONE && (handle & 0x80000000) == 0;
}

#endif
