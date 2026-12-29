/* Apply an animation's pose to selected bones. Both samplers take a valid clip and the number
   of destination nodes. The node mask selects destination nodes, one bit per node. */

#ifndef ANIMATION_NODE_SAMPLING_H
#define ANIMATION_NODE_SAMPLING_H

#include "base_definitions.h"
#include "animation_sampling.h"

struct s_graph_tag;
struct c_animation_in_graph;
struct s_graph_inheritance;
struct real_quaternion_transform;

extern dword g_animation_combined_node_mask[k_animation_node_mask_words];

/* Returns the nodes that are in both masks. A NULL mask means every node, so with one mask NULL the other
   is returned, and with both NULL the result is NULL. Two distinct non-NULL masks use shared storage
   overwritten by the next such call. */
dword const *__fastcall node_masks_combine(dword const *mask, dword const *other);

/* Samples an animation of the graph at a frame position, cut to a whole frame unless interpolate is set.

   Both samplers apply the sample to the pose in transforms, an array aligned to 16 bytes. An overlay
   applies its changes to that pose in proportion to weight. Any other clip blends the pose toward the
   sample, and at full weight (above 0.9999) replaces it. Nodes and components that the clip does not
   store keep their values. Weights at or below k_animation_epsilon leave the pose untouched but still
   fetch the clip data.

   A NULL node_mask selects all nodes. For a clip inherited from another animation graph,
   inheritance maps that graph's nodes to destination nodes.
   A NULL inheritance uses the same node indices in both poses. */
void __fastcall animation_graph_sample_frame(
	s_graph_tag *graph, c_animation_in_graph animation_id, long node_count, real frame, real weight,
	s_graph_inheritance *inheritance, dword const *node_mask, real_quaternion_transform *transforms,
	bool interpolate);

/* Sample from the first frame at ratio 0 to the last at 1. Clamp at either end and request interpolation. */
void __fastcall animation_sample_by_ratio(
	s_graph_tag *graph, c_animation_in_graph animation_id, long node_count, real ratio, real weight,
	s_graph_inheritance *inheritance, dword const *node_mask, real_quaternion_transform *transforms);

/* Intersect two masks in place, replacing mask. Both must point to arrays of
   k_animation_node_mask_words words. Neither can be NULL. */
void __fastcall node_mask_and(dword *mask, dword const *other);

#endif
