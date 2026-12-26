#ifndef HAVOK_CAPSULE_DESCRIPTION_H
#define HAVOK_CAPSULE_DESCRIPTION_H

#include "havok_shape_export.h"
#include "layout_checks.h"
#include <xmmintrin.h>

/* The callbacks copy the radius bits as a word. s_havok_capsule_description sets float
   defaults and s_havok_rounded_primitive_settings reads the endpoints as first and second. */
struct s_havok_capsule_values : s_havok_shape_export_values
{
	char field_8[8];
	__m128 endpoint_a;
	__m128 endpoint_b;
};

class c_havok_capsule_description_view : public c_havok_shape_export_view
{
public:
	__m128 endpoint_a;
	__m128 endpoint_b;

	void havok_capsule_get_description(s_havok_capsule_values *out) const;
	void havok_capsule_set_description(s_havok_capsule_values const *description);
};

CHECK_OFFSET(s_havok_capsule_values, endpoint_a, 0x10);
CHECK_SIZE(s_havok_capsule_values, 0x30);

#endif
