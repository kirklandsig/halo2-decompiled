// @flags /O2 /GL- /GX
// Havok (third-party physics library): constructing a description (a
// distance of 20 and a second distance of 5) in place.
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

struct s_havok_default_sweep_settings : s_havok_radius_description
{
	long wrapped_target;
	float speed_threshold;
	float speed_reduction;

	s_havok_default_sweep_settings()
	{
		wrapped_target = 0;
		speed_threshold = 20.0f;
		speed_reduction = 5.0f;
	}
};

// Builds a sweep settings record in place, with distances of 20 and 5.
// @retail 0x2dc0e0
void __cdecl havok_sweep_settings_construct(void *memory)
{
	new (memory) s_havok_default_sweep_settings;
}
