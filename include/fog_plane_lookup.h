/* Plane fog fills the negative side of a plane or an entire cluster. */

#ifndef FOG_PLANE_LOOKUP_H
#define FOG_PLANE_LOOKUP_H

struct s_fog_state;
union point3f;
union vector3f;

/* Uses the BSP plane if the cluster names one. Only a cluster without one can supply whole-cluster
   fog, with normal set to the view direction. Nearby fog can tint the result even without a tag.
   Returns false for a BSP plane and true for a valid whole-cluster entry even if its tag is missing
   or its flags suppress the fog. */
bool __fastcall fog_state_find_plane(
	s_fog_state *state, long cluster_index, point3f const *point, vector3f const *normal);

/* Returns a pointer to the scenario's s_planar_fog_entry, or NULL if there is no scenario
   or the index is out of range. */
byte *__fastcall scenario_get_planar_fog_entry(long index);

#endif
