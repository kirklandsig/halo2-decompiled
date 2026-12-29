/* Settings exported from a box shape and the view of the shape that reads them. */

#ifndef PHYSLIB_BOX_DESCRIPTION_H
#define PHYSLIB_BOX_DESCRIPTION_H

#include "physlib_shape_export.h"
#include "layout_checks.h"
#include <xmmintrin.h>

/* Holds the user value, rounding radius and half extents read from a box shape. Its layout matches
   s_physlib_default_box_description, the default settings. A box is created from
   s_physlib_rounded_primitive_settings, which begins with the same fields. Only the first vector of that
   record belongs to a box. */
struct s_physlib_box_description : s_physlib_shape_export_values
{
	char pad_8[8];
	__m128 half_extents;
};

/* View of a box shape that exposes the fields exported into s_physlib_box_description. */
class c_physlib_box_description_source : public c_physlib_shape_export_view
{
public:
	__m128 half_extents;

	/* Copies the user value, rounding radius as a word, and half extents from the box shape into out. */
	void physlib_box_export_description(s_physlib_box_description *out) const;
};

CHECK_SIZE(s_physlib_box_description, 0x20);

#endif
