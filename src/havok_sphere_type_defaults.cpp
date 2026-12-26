// @flags /O2 /GL- /GX
// The sphere type callback constructs a description in the caller's storage.
// The radius starts at the default for convex shapes.
#include <new>
#include "havok_sphere_type_defaults.h"

struct s_havok_shape_description
{
	long user_value;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

// The sphere uses the first two fields of s_havok_rounded_primitive_settings.
struct s_havok_radius_description : s_havok_convex_description
{
	float radius;

	s_havok_radius_description();
};

// @retail 0x2df460
void __cdecl havok_sphere_type_init_description(void *memory)
{
	new (memory) s_havok_radius_description;
}
