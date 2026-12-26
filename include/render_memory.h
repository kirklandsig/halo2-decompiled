/* The frame's render memory comes from the 0x27000 bytes in g_render_memory_arena.workspace.
   Each allocation has a handle. At the start of each frame, draw_all_views resets the allocation
   offset so all the space can be reused without clearing the bytes. */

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
    union
    {
        byte field_27020[0x20];
        struct
        {
            byte unknown27020[0x18];
            bool writes_back_cache;  /* the processor's cache must reach the memory before the next draw */
        };
    };
    long record_count;
    byte records[0x6000];
};

extern s_render_memory_arena g_render_memory_arena;

enum { k_render_memory_handle_offset_mask = 0x0fffffff };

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
        result = g_render_memory_arena.workspace.size & k_render_memory_handle_offset_mask;
        g_render_memory_arena.workspace.size = size;
    }
    return result;
}

/* Accepts any handle other than NONE with its highest bit clear. This does not check whether the
   offset lies within the space allocated this frame. */
static inline bool render_memory_handle_valid(long handle)
{
    return handle != NONE && (handle & 0x80000000) == 0;
}

#endif
