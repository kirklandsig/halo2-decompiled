/* A sphere description holds its user value and radius. Its center is the origin in shape space. */

#ifndef HAVOK_SPHERE_EXPORT_H
#define HAVOK_SPHERE_EXPORT_H

#include "havok_shape_export.h"

class c_havok_sphere_source_view : public c_havok_shape_export_view
{
public:
	void havok_sphere_get_description(s_havok_shape_export_values *out) const;
};

void __cdecl havok_sphere_type_get_description(
	c_havok_sphere_source_view const *object, s_havok_shape_export_values *out);

#endif
