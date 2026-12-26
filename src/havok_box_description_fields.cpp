// @flags /O2 /GL-
// Havok (third-party physics library): copies the settings of a box shape out into a description like the one
// it was built from.
#include <xmmintrin.h>

// field_0 holds the user value. field_4 receives the bits of the box's floating-point radius.
struct s_havok_rounded_shape_values
{
	long field_0;
	long field_4;
};

class c_havok_rounded_shape_view
{
public:
	char field_0[0xc];
	long field_c;

	void havok_shape_export_common_fields(s_havok_rounded_shape_values *out) const;
};

struct s_havok_box_description : s_havok_rounded_shape_values
{
	char field_8[8];
	__m128 half_extents;
};

class c_havok_box_description_source : public c_havok_rounded_shape_view
{
public:
	__m128 half_extents;

	void havok_box_export_description(s_havok_box_description *out) const;
};

// Copies the user value, radius and half extents of a box into a description. The fourth component of the
// half extents is copied too; in a box it holds the smallest of the three.
// @retail 0x2fe3f0
void c_havok_box_description_source::havok_box_export_description(s_havok_box_description *out) const
{
	havok_shape_export_common_fields(out);
	out->half_extents = half_extents;
}
