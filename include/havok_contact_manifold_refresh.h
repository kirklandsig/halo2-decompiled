/* A pair of bodies keeps up to four contact points between steps, its manifold. The refresh drops the points
   that separate or slide too far as the bodies move and reports the others in world space. */

#ifndef HAVOK_CONTACT_MANIFOLD_REFRESH_H
#define HAVOK_CONTACT_MANIFOLD_REFRESH_H

struct s_havok_manifold_body;
struct s_havok_manifold_refresh_input;
struct s_havok_contact_manifold_point;
struct s_havok_world_contact_list;
class c_havok_manifold_contact_owner;

/* Drops saved points that lie too deep, separate too far or slide too far.
   Appends the remaining points to out_list in world space.
   Recomputes signed separation along the saved normal. Keeps points strictly between minimum_distance
   and the input's contact margin whose tangential offset is below the input's slide limit. Appends each weighted
   world point with its new separation, saved normal and ID. Releases the IDs of the dropped points, fills gaps
   from the end and lowers count. */
void __cdecl havok_contact_manifold_refresh(
	s_havok_manifold_body const *body_a, s_havok_manifold_body const *body_b,
	s_havok_manifold_refresh_input const *input, float minimum_distance, s_havok_contact_manifold_point *contacts,
	int *count, s_havok_world_contact_list **out_list, c_havok_manifold_contact_owner *owner);

#endif
