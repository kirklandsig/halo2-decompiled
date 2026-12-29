/* Finds the plane fog around a viewer. Plane fog fills the negative side of a plane or an entire
   cluster (a region of the level). */

#ifndef FOG_PLANE_LOOKUP_H
#define FOG_PLANE_LOOKUP_H

struct s_fog_state;
struct s_planar_fog_entry;
union point3f;
union vector3f;

/* Finds the view's plane fog, writes it to state and returns true for a valid whole-cluster fog entry.
   The result is true even if that entry has no tag or its flags suppress the fog.
   If the cluster names a plane in the level geometry (BSP), the function returns false.
   It uses that plane only if it finds the corresponding scenario entry.
   Only a cluster without a BSP plane can supply whole-cluster fog. view_direction is the normal
   of the plane unless a BSP plane replaces it.
   The caller runs fog_state_blend_clusters first. Its plane blend can tint the plane fog in state
   or supply it even without a plane tag. */
bool __fastcall fog_state_find_plane(
	s_fog_state *state, long cluster_index, point3f const *point, vector3f const *view_direction);

/* Returns the scenario's plane fog with this index, or NULL if there is no scenario
   or the index is out of range. */
s_planar_fog_entry *__fastcall scenario_get_planar_fog_entry(long index);

#endif
