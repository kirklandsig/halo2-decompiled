/* A sphere description holds its user value and radius. Its center is the origin in shape space. */

#ifndef HAVOK_SPHERE_EXPORT_H
#define HAVOK_SPHERE_EXPORT_H

class c_havok_sphere_source_view;
struct s_havok_rounded_shape_values;

void __cdecl havok_sphere_type_get_description(
	c_havok_sphere_source_view const *object, s_havok_rounded_shape_values *out);

#endif
