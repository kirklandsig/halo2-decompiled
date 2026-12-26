/* The physics type system saves a convex hull as a list of vertices and a list of planes. */

#ifndef HAVOK_HULL_EXPORT_H
#define HAVOK_HULL_EXPORT_H

class c_havok_hull_description_source;
struct s_havok_convex_hull_description;

/* Copy the user value and radius, replace the planes and unpack the vertices without the unused lanes
   in the final block. */
void __cdecl havok_hull_type_get_description(
	c_havok_hull_description_source const *object, s_havok_convex_hull_description *out);

#endif
