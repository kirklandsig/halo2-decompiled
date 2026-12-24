#ifndef RENDER_SOURCE_STORAGE_H
#define RENDER_SOURCE_STORAGE_H

#include "base_definitions.h"

struct s_record_source;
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
