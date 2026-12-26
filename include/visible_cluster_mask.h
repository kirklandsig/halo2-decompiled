/* The mask of the clusters, one bit for each, that any view has seen in the current frame. */

#ifndef VISIBLE_CLUSTER_MASK_H
#define VISIBLE_CLUSTER_MASK_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "globals.h"

/* The renderer sets bits as clusters become visible. Effects and particles test them before drawing.
   The 64-dword casts in effect_instances.cpp and fullscreen_passes.cpp keep the original code.
   The mask itself holds 64 bytes. */
struct s_visible_cluster_mask
{
	dword bits[k_game_cluster_mask_words];
};

CHECK_OFFSET(s_visible_cluster_mask, bits, 0x0);

CHECK_SIZE(s_visible_cluster_mask, 0x40);

extern s_visible_cluster_mask g_visible_cluster_mask;

#endif
