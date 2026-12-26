// @flags /O2 /GL- /GX
// The type descriptor initializes the same defaults as s_havok_sweep_settings in
// havok_swept_shape_create.cpp. The caller must supply the child before creating the shape.
#include <new>
#include "havok_swept_shape_defaults.h"

struct s_havok_shape_description
{
	long user_value;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

struct s_havok_radius_description : s_havok_convex_description
{
	float radius;

	s_havok_radius_description();
};

struct s_havok_default_sweep_settings : s_havok_radius_description
{
	long child;
	float speed_threshold;
	float speed_reduction;

	s_havok_default_sweep_settings()
	{
		child = 0;
		speed_threshold = 20.0f;
		speed_reduction = 5.0f;
	}
};

// Constructs the settings in storage supplied by the caller.
// @retail 0x2dc0e0
void __cdecl havok_sweep_settings_construct(void *memory)
{
	new (memory) s_havok_default_sweep_settings;
}
