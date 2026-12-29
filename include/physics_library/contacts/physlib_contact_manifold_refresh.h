/* A pair of bodies keeps up to four contact points between steps, its manifold. The refresh drops the points
   that separate or slide too far as the bodies move and reports the others in world space. */

#ifndef PHYSLIB_CONTACT_MANIFOLD_REFRESH_H
#define PHYSLIB_CONTACT_MANIFOLD_REFRESH_H

struct s_physlib_manifold_body;
struct s_physlib_manifold_refresh_input;
struct s_physlib_contact_manifold_point;
struct s_physlib_world_contact_list;
class c_physlib_manifold_contact_owner;

/* Drops saved points that lie too deep, separate too far or slide too far.
   Appends the remaining points to out_list in world space.
   Recomputes signed separation along the saved normal. Keeps points strictly between minimum_distance
   and the input's contact margin whose tangential offset is below the input's slide limit. Appends each weighted
   world point with its new separation, saved normal and ID. Releases the IDs of the dropped points, fills gaps
   from the end and lowers count. */
void __cdecl physlib_contact_manifold_refresh(
	s_physlib_manifold_body const *body_a, s_physlib_manifold_body const *body_b,
	s_physlib_manifold_refresh_input const *input, float minimum_distance, s_physlib_contact_manifold_point *contacts,
	int *count, s_physlib_world_contact_list **out_list, c_physlib_manifold_contact_owner *owner);

#endif
