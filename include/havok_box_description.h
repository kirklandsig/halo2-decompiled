/* Settings exported from a Havok box shape and the shape view that reads them. */

#ifndef HAVOK_BOX_DESCRIPTION_H
#define HAVOK_BOX_DESCRIPTION_H

#include "havok_shape_export.h"
#include "layout_checks.h"
#include <xmmintrin.h>

/* Holds the user value, rounding radius and half extents read from a box shape. Its layout matches
   s_havok_default_box_description, the default settings. A box is created from
   s_havok_rounded_primitive_settings, which begins with the same fields. Only the first vector of that
   record belongs to a box. */
struct s_havok_box_description : s_havok_shape_export_values
{
	char pad_8[8];
	__m128 half_extents;
};

/* View of a box shape that exposes the fields exported into s_havok_box_description. */
class c_havok_box_description_source : public c_havok_shape_export_view
{
public:
	__m128 half_extents;

	/* Copies the user value, rounding radius as a word, and half extents from the box shape into out. */
	void havok_box_export_description(s_havok_box_description *out) const;
};

CHECK_SIZE(s_havok_box_description, 0x20);

#endif
