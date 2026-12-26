/* Node masks and sampling a frame from an animation graph. */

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
   Write or blend into transforms for the selected nodes (NULL selects all). An inherited clip uses
   its node map. Weights at or below k_animation_epsilon leave the pose untouched. */
void __fastcall animation_graph_sample_frame(
	s_graph_tag *graph, c_animation_in_graph animation_id, long node_count, real frame, real weight,
	s_graph_inheritance *inheritance, dword const *node_mask, real_quaternion_transform *transforms,
	bool interpolate);

/* Samples an animation at a fraction of its length. Clamp to the clip ends and request interpolation. */
void __fastcall animation_sample_by_ratio(
	s_graph_tag *graph, c_animation_in_graph animation_id, long node_count, real ratio, real weight,
	s_graph_inheritance *inheritance, dword const *node_mask, real_quaternion_transform *transforms);

/* Intersect two full masks in place, replacing mask. */
void __fastcall node_mask_and(dword *mask, dword const *other);

#endif
