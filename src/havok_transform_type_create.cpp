// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates an object that places a
// child, and builds an object with an identity transform in place.
#include <new>
#include "havok_transform_shape.h"

// Creates a shape that places a child, from its description.
// @retail 0x2df4c0
c_havok_transform_shape *__cdecl havok_transform_type_create(s_havok_transform_shape_input const &info)
{
	return new c_havok_transform_shape(info);
}

struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct s_havok_rotation_columns
{
	__m128 columns[3];

	// the element in a row of a column
	float &element(int row, int column) { return ((float *)columns)[column * 4 + row]; }

	void load_unit_columns()
	{
		columns[0] = _mm_setzero_ps();
		columns[1] = _mm_setzero_ps();
		columns[2] = _mm_setzero_ps();
		element(0, 0) = 1.0f;
		element(1, 1) = 1.0f;
		element(2, 2) = 1.0f;
	}
};

struct s_havok_transform_shape_description : s_havok_shape_description
{
	long wrapped_target;
	s_havok_rotation_columns rotation;
	__m128 translation;

	s_havok_transform_shape_description() : wrapped_target(0)
	{
		rotation.load_unit_columns();
		translation = _mm_setzero_ps();
	}
};

// Constructs the default description of a transformed shape: no child and the identity transform.
// @retail 0x2df520
void __cdecl havok_transform_type_init_description(void *memory)
{
	new (memory) s_havok_transform_shape_description();
}
