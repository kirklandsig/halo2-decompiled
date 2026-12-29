/* Sphere and box queries report either a contact point or an overlapping pair. */

#ifndef HAVOK_SPHERE_BOX_QUERIES_H
#define HAVOK_SPHERE_BOX_QUERIES_H

struct s_havok_sphere_box_body;
class c_havok_sphere_box_overlap_collector;

/* Reports the contact of the sphere and the box to the collector. The box is rounded: its radius moves the
   faces, edges and corners out. The contact has the nearest point on the rounded box, with the signed gap in the
   fourth component (w), and the normal that points out of the box.
   The query tests the sphere center against the box before rounding. Outside, it accepts gaps up to and
   including the tolerance. On or inside the box, it uses the nearest face and skips the tolerance test.
   Both bodies have the layout of s_havok_sphere_box_body and input has the layout of s_havok_sphere_box_input
   (sphere_box_contact.h). The collector uses the c_havok_collision_point_collector interface
   (havok_flip_collectors.h). */
void __cdecl havok_sphere_box_closest_points(void const *sphere_body, void const *box_body, void const *input,
	void *collector);

/* Reports the pair if the sphere center is closer to the box than the sum of the sphere radius and the
   box rounding radius. Ignores the input tolerance. */
void __cdecl havok_sphere_box_penetrations(
	s_havok_sphere_box_body const *sphere_body, s_havok_sphere_box_body const *box_body, void const *input,
	c_havok_sphere_box_overlap_collector *collector);

#endif
