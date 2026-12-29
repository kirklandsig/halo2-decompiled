/* Closest points and linear casts for a box against a sphere, with the box first. */

#ifndef PHYSLIB_BOX_SPHERE_CAST_H
#define PHYSLIB_BOX_SPHERE_CAST_H

/* Reports the point on the sphere if separation is at most the input tolerance. A sphere center
   inside or on the box always gives a contact, with the nearest face supplying the normal. */
void __cdecl physlib_box_sphere_closest_points(
	void const *box_body, void const *sphere_body, void const *input, void *collector);

/* Casts the box along the input path against the sphere. The collector receives the hit, with the
   fraction of the path in the fourth component of its point. Internally it casts the sphere along the
   reversed path and restores box-first results. The optional start collector receives the starting
   contact if its separation is below tolerance, even on a miss. The point of that contact is shifted
   by the path times the signed separation. */
void __cdecl physlib_box_sphere_linear_cast(
	void const *box_body, void const *sphere_body, void const *input, void *collector, void *start_collector);

#endif
