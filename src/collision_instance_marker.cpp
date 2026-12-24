#include "collision_instance_markers.h"
#include "word_holder_2df1f0.h"

// @flags /O2 /arch:SSE /Gr

struct __declspec(align(16)) s_collision_marker_hit
{
	byte field_00[0x14];
	real field_14;
	byte field_18[8];
};

class c_collision_marker_callback
{
public:
	virtual void v0(void const *context, s_collision_marker_hit const *result) {}
};

void *c_marker_collection::c_marker_object::v3()
{
	return ((c_havok_shape_user_value *)this)->havok_shape_get_base_type();
}

// Reports a candidate instance to the ray callback with the supplied context and a hit fraction of one.
// @retail 0x244be0
void c_marker_collection::c_marker_object::collision_marker_report_hit(void const *query, void const *context, c_collision_marker_callback *callback)
{
	s_collision_marker_hit result;
	result.field_14 = 1.0f;
	callback->v0(context, &result);
}
