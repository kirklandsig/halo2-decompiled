/* For an object that stores its node orientations, this mask selects the nodes to animate now.
   The renderer can have the remaining nodes sampled when it needs them. */

#ifndef SAMPLE_MASK_STORAGE_H
#define SAMPLE_MASK_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "animation_sampling.h"

/* Object transforms invert the model's deferred node mask and clear bits past the last node. */
struct s_sample_mask_storage
{
	dword mask[k_animation_node_mask_words];
};

CHECK_OFFSET(s_sample_mask_storage, mask, 0x0);
CHECK_SIZE(s_sample_mask_storage, 0x20);

extern s_sample_mask_storage g_sample_mask_storage;

#endif
