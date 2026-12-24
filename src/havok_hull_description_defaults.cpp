// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructing a description in place,
// with two words of 0x80000000 (-0 as floats) among its zeros.
#include <new>

struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

struct s_havok_radius_description : s_havok_convex_description
{
	float field_4;

	s_havok_radius_description();
};

struct s_havok_default_hull_info : s_havok_radius_description
{
	unsigned long field_8;
	unsigned long field_c;
	unsigned long field_10;
	unsigned long field_14;
	unsigned long field_18;
	unsigned long field_1c;

	s_havok_default_hull_info()
	{
		field_8 = 0;
		field_c = 0;
		field_10 = 0x80000000;
		field_14 = 0;
		field_18 = 0;
		field_1c = 0x80000000;
	}
};

// Initializes a hull description in place with empty vertex and plane arrays and the default radius.
// @retail 0x2fd110
void __cdecl havok_hull_type_init_description(void *memory)
{
	new (memory) s_havok_default_hull_info;
}
