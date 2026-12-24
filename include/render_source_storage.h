#ifndef RENDER_SOURCE_STORAGE_H
#define RENDER_SOURCE_STORAGE_H

/* The three render queues that render_queue.cpp fills with the visible materials and the passes draw from:
   queue 0 is for the view, 1 for what a light falls on and 2 for what casts a shadow in it. */

#include "base_definitions.h"

struct s_record_source;

/* One render queue. Bit n of flags is set when some source draws in render mode n. Drawing starts at the
   source first: a batch that is drawn on its own is added behind the others, with first moved to it and
   the flags of the others kept in saved_flags. */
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
