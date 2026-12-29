// @flags /O2 /GL- /GX
// Two callbacks of the transform shape's type descriptor. One creates the shape from a description. The other
// sets a description in caller-supplied storage to its defaults. A transform shape places another shape, its
// child, by a transform. The table is g_physlib_transform_shape_callback_table in physlib_class_descriptors.cpp.

#include <new>
#include "physlib_shape_descriptions.h"
#include "physlib_transform_shape.h"
#include "physlib_transform_type_create.h"

// @retail 0x2df4c0
c_physlib_transform_shape *__cdecl physlib_transform_type_create(s_physlib_transform_shape_input const &info)
{
	return new c_physlib_transform_shape(info);
}

struct s_physlib_rotation_columns
{
	__m128 columns[3];

	// Returns a reference to the rotation element at the given row and column.
	// Each column occupies four floats even though the rotation uses only three rows.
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

// A description with its defaults: user value zero, no child and the identity transform.
// The factory reads the same record as s_physlib_transform_shape_input, with the rotation and
// translation as four columns.
struct s_physlib_transform_shape_description : s_physlib_shape_description
{
	long child;
	s_physlib_rotation_columns rotation;
	__m128 translation;

	s_physlib_transform_shape_description() : child(0)
	{
		rotation.load_unit_columns();
		translation = _mm_setzero_ps();
	}
};

// Constructs a description with no child and the identity transform in the supplied memory.
// Supply a child before calling physlib_transform_type_create. The shape constructor retains it.
// @retail 0x2df520
void __cdecl physlib_transform_type_init_description(void *memory)
{
	new (memory) s_physlib_transform_shape_description();
}
