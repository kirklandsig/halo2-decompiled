// @flags /O2 /GL-
// Havok (third-party physics library): copying an object's description out,
// as a free function.
#include <xmmintrin.h>
#include "havok_shape_extents.h"

struct s_havok_transform_shape_values
{
	long field_0;
	long field_4;
	char field_8[8];
	__m128 field_10;
	__m128 field_20;
	__m128 field_30;
	__m128 field_40;
};

class c_havok_bounded_child
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
	virtual void slot6(s_extent_transform const *transform, long arg_1, long arg_2) = 0;
};

class c_havok_transform_shape_view
{
public:
	char field_0[0xc];
	c_havok_bounded_child *target;
	__m128 field_10;
	__m128 field_20;
	__m128 field_30;
	__m128 field_40;

	void havok_transform_shape_get_description(s_havok_transform_shape_values *out) const;
	void havok_transform_shape_get_bounds(s_extent_transform const *transform, long arg_1, long arg_2);
};

// Copies the description of a transformed shape out, as an operation of its type descriptor.
// @retail 0x2df4a0
void __cdecl havok_transform_type_get_description(c_havok_transform_shape_view const *object, s_havok_transform_shape_values *out)
{
	object->havok_transform_shape_get_description(out);
}
