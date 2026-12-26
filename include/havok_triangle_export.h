/* The triangle type exports the settings needed to build another triangle. */

#ifndef HAVOK_TRIANGLE_EXPORT_H
#define HAVOK_TRIANGLE_EXPORT_H

#include "havok_shape_export.h"
#include <xmmintrin.h>

struct s_havok_triangle_description;

class c_havok_triangle_description_source : public c_havok_shape_export_view
{
public:
	__m128 corners[3];

	void havok_triangle_export_description(s_havok_triangle_description *out) const;
};

/* The triangle description includes the user value, radius and all three vertices. */
void __cdecl havok_triangle_type_get_description(
	c_havok_triangle_description_source const *object, s_havok_triangle_description *out);

#endif
