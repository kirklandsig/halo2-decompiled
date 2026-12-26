/* Fog fades between nearby clusters as the camera moves. Skies can add a third layer. */

#ifndef FOG_CLUSTER_BLENDING_H
#define FOG_CLUSTER_BLENDING_H

union point3f;
union vector3f;
struct s_fog_state;

/* Adds the nearby fogs to a cleared result. Weight falls from 1 at zero distance to 0 at the
   blend distance. Only clusters without a fog entry sample their sky along view_direction.
   Only scenario entries tint plane fog. Only the viewer's own entry supplies the layer flags. */
void __fastcall fog_state_blend_clusters(
	long view_cluster_index, point3f const *view_position, vector3f const *view_direction,
	s_fog_state *result);

#endif
