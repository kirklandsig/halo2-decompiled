/* The mask of the clusters, one bit for each, that any view has seen in the current frame. */

#ifndef CLUSTER_MASK_STORAGE_H
#define CLUSTER_MASK_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "globals.h"

/* The renderer sets bits as clusters become visible. Effects and particles test them before drawing.
   The 64-dword casts in effect_instances.cpp and fullscreen_passes.cpp keep the original code.
   The mask itself holds 64 bytes. */
struct s_cluster_mask_storage
{
	dword bits[k_game_cluster_mask_words];
};

CHECK_OFFSET(s_cluster_mask_storage, bits, 0x0);

CHECK_SIZE(s_cluster_mask_storage, 0x40);

extern s_cluster_mask_storage g_cluster_mask_storage;

#endif
