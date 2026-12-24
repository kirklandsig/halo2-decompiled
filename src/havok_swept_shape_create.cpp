// @flags /O2 /GL- /GX
// Havok (third-party physics library): a description's constructor (a
// distance of 20 and a second distance of 5), creating the child-carrying
// object from its own description, and copying an object's description out
// as a free function.
#include "havok_referenced_objects.h"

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

struct s_havok_sweep_settings : s_havok_radius_description
{
	long wrapped_target;
	float speed_threshold;
	float speed_reduction;

	s_havok_sweep_settings();
};

// Specifies the child shape and the two distances used by its sweep wrapper.
// @retail 0x2dc030
s_havok_sweep_settings::s_havok_sweep_settings()
{
	wrapped_target = 0;
	speed_threshold = 20.0f;
	speed_reduction = 5.0f;
}

struct s_havok_swept_shape_description;

class c_havok_swept_shape : public c_havok_referenced_object
{
public:
	REFERENCED_NEW_2D88A0(0x22)

	char unknown8[0x38];

	c_havok_swept_shape(s_havok_swept_shape_description const &info);
};

// Creates a swept shape from its settings.
// @retail 0x2dc060
c_havok_swept_shape *__cdecl havok_swept_shape_create_from_settings(s_havok_swept_shape_description const &info)
{
	return new c_havok_swept_shape(info);
}

struct s_havok_swept_shape_values;

class c_havok_swept_shape_values_view
{
public:
	void havok_swept_shape_get_settings(s_havok_swept_shape_values *out) const;
};

// Copies the settings of a swept shape out, as a callback of its type descriptor.
// @retail 0x2dc0c0
void __cdecl havok_swept_shape_export_settings(c_havok_swept_shape_values_view const *object, s_havok_swept_shape_values *out)
{
	object->havok_swept_shape_get_settings(out);
}
