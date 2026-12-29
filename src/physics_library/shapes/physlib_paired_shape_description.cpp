// @flags /O2 /GL- /GX
// A paired shape joins a shape that supplies the bounds with a child shape that is tested inside them.
// Its description, the record that such a shape is built from, carries a user value and two child references.
// It can start empty or take its values from an existing shape.

#include <new>
#include "physlib_shape_descriptions.h"
#include "physlib_paired_shape_export.h"
#include "physlib_paired_shape_description.h"
#include "shape_user_value.h"

// A description whose constructor clears it, with the fields of s_physlib_paired_shape_description in
// physlib_paired_shape_export.h. The base holds the user value.
struct s_physlib_empty_paired_shape : s_physlib_shape_description
{
	long bounding_shape;
	long child;

	s_physlib_empty_paired_shape() : bounding_shape(0), child(0) {}
};

// Initializes the description in the caller's storage with the user value and both child references cleared.
// @retail 0x2fe120
void __cdecl physlib_paired_shape_init_description(void *memory)
{
	new (memory) s_physlib_empty_paired_shape();
}

// Copy the user value and both child pointers into the description.
// The copy leaves both reference counts unchanged.
// @retail 0x2fe170
void c_physlib_paired_shape_source::physlib_paired_shape_export_description(s_physlib_paired_shape_description *out) const
{
	shape_header.physlib_shape_get_user_value(&out->user_value);
	out->bounding_shape = bounding_shape;
	out->child = child;
}
