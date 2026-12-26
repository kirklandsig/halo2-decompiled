/* The triangle type exports the settings needed to build another triangle. */

#ifndef HAVOK_TRIANGLE_EXPORT_H
#define HAVOK_TRIANGLE_EXPORT_H

class c_havok_triangle_description_source;
struct s_havok_triangle_description;

/* The triangle description includes the user value, radius and all three vertices. */
void __cdecl havok_triangle_type_get_description(
	c_havok_triangle_description_source const *object, s_havok_triangle_description *out);

#endif
