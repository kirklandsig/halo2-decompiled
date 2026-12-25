/* An allocated sphere set copies its spheres from a description and uses the same bounds and ray tests as
   a sphere set in a physics model. */

#ifndef HAVOK_MULTISPHERE_CONSTRUCTION_H
#define HAVOK_MULTISPHERE_CONSTRUCTION_H

class c_havok_triangle_description_source;
struct s_havok_triangle_description;

/* The triangle description includes the user value, radius and all three vertices. */
void __cdecl havok_triangle_type_get_description(
	c_havok_triangle_description_source const *object, s_havok_triangle_description *out);

#endif
