// @flags /O2 /Ob1 /GL- /GX
// The motion deactivator tracks position and rotation against strict and relaxed limits.
// Each sleep test multiplies the squared change in rotation by the shape's squared radius.

#include "havok_motion_deactivator.h"
#include <float.h>
#include "havok_deactivator_construction.h"
#include "havok_world_object_descriptions.h"

enum
{
	k_havok_type_descriptor_size = 0x28
};

#define k_default_strict_distance_limit 0.01f
#define k_default_strict_angle_limit 0.005f
#define k_default_relaxed_distance_limit 0.1f
#define k_default_relaxed_angle_limit 0.2f

// The motion deactivator reserves 0x28 bytes for its writable type descriptor.
struct s_havok_deactivator_class
{
	unsigned char opaque[k_havok_type_descriptor_size];
};
s_havok_deactivator_class g_havok_motion_deactivator_type;

// @retail 0x314370
void *c_havok_motion_deactivator::get_type_descriptor()
{
	return &g_havok_motion_deactivator_type;
}

// After the base destructor runs, havok_deactivator_free returns the block under tag 0x26.
// @retail 0x3146e0 deleting c_havok_motion_deactivator

// Both histories start at FLT_MAX so the first sleep tests save the body's actual pose.
// The radius is half the diagonal of the shape's bounding box. A missing shape sets radius_squared to -1.
// @retail 0x314710
c_havok_motion_deactivator::c_havok_motion_deactivator(hkEntity *entity)
{
	strict_distance_limit = k_default_strict_distance_limit;
	strict_angle_limit = k_default_strict_angle_limit;
	relaxed_distance_limit = k_default_relaxed_distance_limit;
	relaxed_angle_limit = k_default_relaxed_angle_limit;
	__m128 outside = _mm_set_ss(FLT_MAX);
	outside = _mm_shuffle_ps(outside, outside, 0);
	_mm_store_ps(strict_position.m128_f32, outside);
	_mm_store_ps(relaxed_position.m128_f32, outside);
	_mm_store_ps(strict_rotation.m128_f32, _mm_setzero_ps());
	strict_rotation.m128_f32[3] = 1.0f;
	_mm_store_ps(relaxed_rotation.m128_f32, _mm_setzero_ps());
	relaxed_rotation.m128_f32[3] = 1.0f;
	update_radius_squared((c_havok_deactivation_shape const *)((c_havok_entity_configuration const *)entity)->collision_shape);
}

// Restore the limits and start fresh pose histories. The description stores the squared
// radius as the bits of a float in a long.
// @retail 0x3147c0
c_havok_motion_deactivator::c_havok_motion_deactivator(s_havok_deactivation_settings const *description)
{
	strict_distance_limit = description->strict_distance_limit;
	strict_angle_limit = description->strict_angle_limit;
	relaxed_distance_limit = description->relaxed_distance_limit;
	relaxed_angle_limit = description->relaxed_angle_limit;
	__m128 outside = _mm_set_ss(FLT_MAX);
	outside = _mm_shuffle_ps(outside, outside, 0);
	_mm_store_ps(strict_position.m128_f32, outside);
	_mm_store_ps(relaxed_position.m128_f32, outside);
	_mm_store_ps(strict_rotation.m128_f32, _mm_setzero_ps());
	strict_rotation.m128_f32[3] = 1.0f;
	_mm_store_ps(relaxed_rotation.m128_f32, _mm_setzero_ps());
	relaxed_rotation.m128_f32[3] = 1.0f;
	radius_squared = *(float const *)&description->radius_squared;
}
