/* Finds the plane fog around a viewer: a fog that fills the space on the negative side of a plane, or a
   whole cluster. */

#ifndef FOG_PLANE_LOOKUP_H
#define FOG_PLANE_LOOKUP_H

struct s_fog_state;
union point3f;
union vector3f;

/* Returns true for a valid whole-cluster fog entry, even if its tag is missing or its flags suppress the
   fog. */
bool __fastcall fog_state_find_plane(
	s_fog_state *state, long cluster_index, point3f const *point, vector3f const *normal);

#endif
