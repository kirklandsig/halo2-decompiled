/* Convex collision tests use the furthest corner along a direction to find a triangle's reach. */

#ifndef HAVOK_TRIANGLE_SUPPORT_VERTEX_H
#define HAVOK_TRIANGLE_SUPPORT_VERTEX_H

class c_havok_hull_description_source;
struct s_havok_convex_hull_description;

/* The convex hull's type descriptor uses this callback to export a hull description. */
void __cdecl havok_hull_type_get_description(
	c_havok_hull_description_source const *object, s_havok_convex_hull_description *out);

#endif
