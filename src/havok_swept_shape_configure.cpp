// @flags /O2 /GL-
// The type descriptor updates the user value and speed settings of an existing swept shape.
// The child and radius in the description are ignored.

#include "havok_swept_shape_configure.h"

struct s_havok_sweep_settings
{
	long user_value;
	char field_4[4];
	long child;
	float speed_threshold;
	float speed_reduction;
};

class c_havok_swept_shape
{
public:
	char field_0[0x20];
	float speed_threshold_squared;
	float speed_threshold;
	float speed_reduction;
	float reduced_speed_threshold_squared;

	void havok_swept_shape_set_settings(s_havok_sweep_settings const *settings);
};

// @retail 0x2dc0d0
void __cdecl havok_swept_shape_apply_settings(c_havok_swept_shape *object, s_havok_sweep_settings const *description)
{
	object->havok_swept_shape_set_settings(description);
}
