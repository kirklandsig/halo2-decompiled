#ifndef HAVOK_BOX_DESCRIPTION_H
#define HAVOK_BOX_DESCRIPTION_H

#include "havok_shape_export.h"
#include "layout_checks.h"
#include <xmmintrin.h>

/* c_havok_box_description_source reads the user value, rounding radius and half extents
   from a box shape into this description. Its layout matches s_havok_default_box_description.
   Export copies the radius as a word.
   Only the first vector of s_havok_rounded_primitive_settings belongs to a box. */
struct s_havok_box_description : s_havok_shape_export_values
{
	char pad_8[8];
	__m128 half_extents;
};

class c_havok_box_description_source : public c_havok_shape_export_view
{
public:
	__m128 half_extents;

	void havok_box_export_description(s_havok_box_description *out) const;
};

CHECK_SIZE(s_havok_box_description, 0x20);

#endif
