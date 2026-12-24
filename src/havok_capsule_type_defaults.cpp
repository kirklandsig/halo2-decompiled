// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructing a description with two
// vectors, the second (1, 0, 0, 0), in place, and copying an object's
// description out as a free function.
#include <new>
#include <xmmintrin.h>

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

struct s_havok_capsule_description : s_havok_radius_description
{
	__m128 endpoint_a;
	__m128 endpoint_b;

	s_havok_capsule_description()
	{
		endpoint_a.m128_f32[0] = 0.0f;
		endpoint_a.m128_f32[1] = 0.0f;
		endpoint_a.m128_f32[2] = 0.0f;
		endpoint_a.m128_f32[3] = 0.0f;
		endpoint_b.m128_f32[0] = 1.0f;
		endpoint_b.m128_f32[1] = 0.0f;
		endpoint_b.m128_f32[2] = 0.0f;
		endpoint_b.m128_f32[3] = 0.0f;
	}
};

// Constructs the default description of a capsule in the given memory.
// @retail 0x2df380
void __cdecl havok_capsule_type_init_description(void *memory)
{
	new (memory) s_havok_capsule_description;
}

struct s_havok_rounded_shape_values;

class c_havok_sphere_source_view
{
public:
	void havok_sphere_get_description(s_havok_rounded_shape_values *out) const;
};

// Copies the description of a sphere out, as an operation of its type descriptor.
// @retail 0x2df3e0
void __cdecl havok_sphere_type_get_description(c_havok_sphere_source_view const *object, s_havok_rounded_shape_values *out)
{
	object->havok_sphere_get_description(out);
}
