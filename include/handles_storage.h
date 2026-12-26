/* When a block leaves the decal vertex cache, the game removes the group of decals that used it. */

#ifndef HANDLES_STORAGE_H
#define HANDLES_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

enum { k_decal_vertex_cache_block_count = 1024 };

/* The low 16 bits of a vertex block index select the slot. It holds the first decal index of the
   group that shares the block, or NONE for an empty slot. */
struct s_handles_storage
{
	dword handles[k_decal_vertex_cache_block_count];
};
CHECK_OFFSET(s_handles_storage, handles, 0x0);
CHECK_SIZE(s_handles_storage, 0x1000);

extern s_handles_storage g_handles_storage;

#endif
