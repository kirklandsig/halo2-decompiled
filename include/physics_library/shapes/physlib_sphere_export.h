/* Copies a sphere's user value and radius into its description. The center is the origin in shape space.
   The sphere type's callback, physlib_sphere_type_get_description, calls physlib_sphere_get_description
   to make the copy. */

#ifndef PHYSLIB_SPHERE_EXPORT_H
#define PHYSLIB_SPHERE_EXPORT_H

#include "physlib_shape_export.h"

class c_physlib_sphere_source_view : public c_physlib_shape_export_view
{
public:
	void physlib_sphere_get_description(s_physlib_shape_export_values *out) const;
};

void __cdecl physlib_sphere_type_get_description(
	c_physlib_sphere_source_view const *object, s_physlib_shape_export_values *out);

#endif
