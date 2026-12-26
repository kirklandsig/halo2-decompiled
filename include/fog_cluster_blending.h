/* Fog fades between nearby clusters as the camera moves. Skies can add a third layer. */

#ifndef FOG_CLUSTER_BLENDING_H
#define FOG_CLUSTER_BLENDING_H

union point3f;
union vector3f;
struct s_fog_state;

/* Weights nearby fogs by distance and samples skies along view_direction. Only scenario fog
   entries tint the plane fog. Only the viewer's own entry supplies the flags that disable layers. */
void __fastcall fog_state_blend_clusters(
	long view_cluster_index, point3f const *view_position, vector3f const *view_direction,
	s_fog_state *result);

#endif
