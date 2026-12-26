/* Plane fog fills the negative side of a plane or an entire cluster. */

#ifndef FOG_PLANE_LOOKUP_H
#define FOG_PLANE_LOOKUP_H

struct s_fog_state;
union point3f;
union vector3f;

/* Prefers a BSP plane. Otherwise uses the view direction as the normal. Nearby fog can tint
   the result even without a tag. Returns true only for a valid whole-cluster entry, including
   one whose tag is missing or whose flags suppress the fog. */
bool __fastcall fog_state_find_plane(
	s_fog_state *state, long cluster_index, point3f const *point, vector3f const *normal);

#endif
