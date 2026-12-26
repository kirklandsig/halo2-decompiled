// @flags /O2 /GL- /GX
// A paired shape description carries a user value and two child references.
// It can start empty or take its values from an existing shape.

#include <new>
#include "havok_paired_shape_description.h"

struct s_havok_shape_description
{
	long user_value;

	s_havok_shape_description();
};

struct c_havok_shape_user_value
{
	char reference_header[8];
	long user_value;

	void havok_shape_get_user_value(long *value) const;
};

struct s_havok_empty_paired_shape : s_havok_shape_description
{
	long bounding_shape;
	long ray_target;

	s_havok_empty_paired_shape() : bounding_shape(0), ray_target(0) {}
};

// Construct the description in the caller's storage with both child references cleared.
// @retail 0x2fe120
void __cdecl havok_paired_shape_init_description(void *memory)
{
	new (memory) s_havok_empty_paired_shape();
}

struct s_havok_paired_shape_description
{
	long user_value;
	long bounding_shape;
	long ray_target;
};

class c_havok_paired_shape_source
{
public:
	char field_0[0xc];
	long bounding_shape;
	long ray_target;

	void havok_paired_shape_export_description(s_havok_paired_shape_description *out) const;
};

// Export copies the child references without increasing their reference counts.
// @retail 0x2fe170
void c_havok_paired_shape_source::havok_paired_shape_export_description(s_havok_paired_shape_description *out) const
{
	((c_havok_shape_user_value const *)this)->havok_shape_get_user_value(&out->user_value);
	out->bounding_shape = bounding_shape;
	out->ray_target = ray_target;
}
