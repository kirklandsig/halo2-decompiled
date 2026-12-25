/* The default sweep settings and type callbacks let the game create a swept shape from a description and
   read its settings back. */

#ifndef HAVOK_SWEPT_SHAPE_CREATE_H
#define HAVOK_SWEPT_SHAPE_CREATE_H

class c_havok_swept_shape;
struct s_havok_swept_shape_description;
class c_havok_swept_shape_values_view;
struct s_havok_swept_shape_values;

c_havok_swept_shape *__cdecl havok_swept_shape_create_from_settings(
	s_havok_swept_shape_description const &info);
void __cdecl havok_swept_shape_export_settings(
	c_havok_swept_shape_values_view const *object, s_havok_swept_shape_values *out);

#endif
