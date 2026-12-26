/* The swept shape type can build a wrapper from settings and copy those settings back out. */

#ifndef HAVOK_SWEPT_SHAPE_CREATE_H
#define HAVOK_SWEPT_SHAPE_CREATE_H

class c_havok_swept_shape;
struct s_havok_swept_shape_description;
class c_havok_swept_shape_values_view;
struct s_havok_swept_shape_values;

/* Requires a non-null info.child. Returns a new wrapper that retains the child, uses its radius
   and starts without an owner or displacement. */
c_havok_swept_shape *__cdecl havok_swept_shape_create_from_settings(
	s_havok_swept_shape_description const &info);

/* Copies the user value, radius, child address and both speed settings to out.
   Copying the child address takes no additional reference. */
void __cdecl havok_swept_shape_export_settings(
	c_havok_swept_shape_values_view const *object, s_havok_swept_shape_values *out);

#endif
