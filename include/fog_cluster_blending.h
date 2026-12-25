/* Blends the fogs of the clusters around a viewer into one, so that the fog changes smoothly from cluster
   to cluster. */

#ifndef FOG_CLUSTER_BLENDING_H
#define FOG_CLUSTER_BLENDING_H

union point3f;
union vector3f;
struct s_fog_cluster_blend_result;

/* Blends nearby clusters into the view. */
void __fastcall fog_state_blend_clusters(
	long view_cluster_index, point3f const *view_position, vector3f const *view_direction,
	s_fog_cluster_blend_result *result);

#endif
