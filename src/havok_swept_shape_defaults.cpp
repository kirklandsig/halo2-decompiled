// @flags /O2 /GL- /GX
// This type descriptor callback constructs a sweep settings record with the default speeds and a null child.
// The caller must supply the child before creating the shape.
#include <new>
#include "havok_swept_shape_defaults.h"
#include "havok_shape_descriptions.h"

// The descriptor builds the same five words as s_havok_sweep_settings with an inline constructor.
struct s_havok_default_sweep_settings : s_havok_radius_description
{
	long child;
	float speed_threshold;
	float speed_reduction;

	s_havok_default_sweep_settings()
	{
		child = 0;
		speed_threshold = k_havok_default_sweep_speed_threshold;
		speed_reduction = k_havok_default_sweep_speed_reduction;
	}
};

// Constructs the settings in storage supplied by the caller.
// @retail 0x2dc0e0
void __cdecl havok_sweep_settings_construct(void *memory)
{
	new (memory) s_havok_default_sweep_settings;
}
