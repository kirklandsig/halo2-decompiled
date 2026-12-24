// @flags /O2 /GL-
// Havok copies a capsule's settings into a description that can be used to build another capsule.
#include <xmmintrin.h>

// The first field holds the user value and the second holds the bits of the radius.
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

struct s_havok_capsule_values : s_havok_rounded_shape_values
{
	char field_8[8];
	__m128 endpoint_a;
	__m128 endpoint_b;
};

class c_havok_capsule_source_view : public c_havok_rounded_shape_view
{
public:
	__m128 endpoint_a;
	__m128 endpoint_b;

	void havok_capsule_get_description(s_havok_capsule_values *out) const;
};

// Copies the user value, the radius and both end points. The fourth term of each end point goes along.
// @retail 0x2ddcd0
void c_havok_capsule_source_view::havok_capsule_get_description(s_havok_capsule_values *out) const
{
	havok_shape_export_common_fields(out);
	out->endpoint_a = endpoint_a;
	out->endpoint_b = endpoint_b;
}
