/* Which decals have their vertices in each of the 1024 blocks of the decal vertex cache
   (g_decal_vertex_cache), so that they can be deleted when their block is thrown out. */
#ifndef HANDLES_STORAGE_H
#define HANDLES_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

/* the index of the first decal of the group in each block, or NONE */
struct s_handles_storage
{
    dword handles[1024];
};

extern s_handles_storage g_handles_storage;
typedef char assert_handles_offset_0[(offsetof(s_handles_storage, handles) == 0x0) ? 1 : -1];

typedef char assert_handles_size[(sizeof(s_handles_storage) == 0x1000) ? 1 : -1];

#endif
