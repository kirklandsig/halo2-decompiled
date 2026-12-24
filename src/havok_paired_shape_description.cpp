// @flags /O2 /GL- /GX
// Havok (third-party physics library): builds an object with two cleared
// fields in place, and copies its values out.
#include <new>

struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct c_havok_shape_user_value
{
	char unknown0[8];
	long field_8;

	void havok_shape_get_user_value(long *value) const;
};

struct s_havok_empty_paired_shape : s_havok_shape_description
{
	long bounding_shape;
	long ray_target;

	s_havok_empty_paired_shape() : bounding_shape(0), ray_target(0) {}
};

// Constructs a paired shape description in place with both child references cleared.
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

// Copies the user value and references to the bounding shape and ray target into the description.
// @retail 0x2fe170
void c_havok_paired_shape_source::havok_paired_shape_export_description(s_havok_paired_shape_description *out) const
{
	((c_havok_shape_user_value const *)this)->havok_shape_get_user_value(&out->user_value);
	out->bounding_shape = bounding_shape;
	out->ray_target = ray_target;
}
