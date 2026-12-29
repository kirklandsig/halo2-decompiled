/* The triangle type exports the settings needed to build another triangle. */

#ifndef PHYSLIB_TRIANGLE_EXPORT_H
#define PHYSLIB_TRIANGLE_EXPORT_H

#include "physlib_shape_export.h"
#include <xmmintrin.h>

struct s_physlib_triangle_description;

class c_physlib_triangle_description_source : public c_physlib_shape_export_view
{
public:
	__m128 corners[3];

	void physlib_triangle_export_description(s_physlib_triangle_description *out) const;
};

/* Exports the triangle's user value, radius and all three vertices into out. */
void __cdecl physlib_triangle_type_get_description(
	c_physlib_triangle_description_source const *object, s_physlib_triangle_description *out);

#endif
