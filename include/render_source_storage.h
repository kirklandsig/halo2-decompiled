#ifndef RENDER_SOURCE_STORAGE_H
#define RENDER_SOURCE_STORAGE_H

/* The three render queues that render_queue.cpp fills with the visible materials and the passes draw from:
   queue 0 is for the view, 1 for what a light falls on and 2 for what casts a shadow in it. */

#include "base_definitions.h"

struct s_record_source;

/* Bit n of flags means at least one source in the current batch requests render mode n.
   To draw a batch separately, the renderer saves the old mask in saved_flags, clears flags and
   sets first to the index where it starts appending sources. Drawing starts at that index. */
struct s_record_sources
{
    dword capacity;
    long count;
    dword flags;
    long first;
    dword saved_flags;
    s_record_source *sources;
};

struct s_render_source_storage
{
    s_record_sources groups[3];
};

extern s_render_source_storage g_render_source_storage;

#endif
