// @flags /O2 /Ob1 /GL- /GX
// The physics library builds a motion deactivator from an entity or from saved settings.
// The deactivator checks whether a body has moved little enough to sleep.
// Both constructors reset the reference poses of the strict and relaxed sleep tests. Each test compares the body
// with its own reference pose and replaces that pose only when the body fails.
// Each sleep test multiplies the squared change in rotation by the shape's squared radius.

#include "physlib_motion_deactivator.h"
#include "physlib_shuffle_orders.h"
#include <float.h>
#include "physlib_deactivator_construction.h"
#include "physlib_world_object_descriptions.h"

#define k_default_strict_distance_limit 0.01f
#define k_default_strict_rotation_distance_limit 0.005f
#define k_default_relaxed_distance_limit 0.1f
#define k_default_relaxed_rotation_distance_limit 0.2f

// physlib_class_descriptors.cpp fills in the descriptor at startup.
s_physlib_type_descriptor_storage g_physlib_motion_deactivator_type;

// Returns the shared type descriptor for motion deactivators.
// @retail 0x314370
void *c_physlib_motion_deactivator::get_type_descriptor()
{
	return &g_physlib_motion_deactivator_type;
}

// The compiler generates the deleting destructor. If deletion releases the storage, operator delete returns
// the block to the physics allocator under k_physlib_deactivator_tag after the base destructor runs.
// If construction fails, physlib_deactivator_free returns the block under the same tag.
// @retail 0x3146e0 deleting c_physlib_motion_deactivator

// Initializes the entity's motion deactivator with default sleep limits. The reference positions start at FLT_MAX,
// so the first run of each sleep test fails and saves the body's actual pose. The reference rotations start as the
// quaternion for no rotation, with x, y and z zero and w one. The radius is half the diagonal of the
// shape's bounding box. With no shape, update_radius_squared stores -1 to mark the radius as unset.
// @retail 0x314710
c_physlib_motion_deactivator::c_physlib_motion_deactivator(c_physlib_entity_view *entity)
{
	strict_distance_limit = k_default_strict_distance_limit;
	strict_rotation_distance_limit = k_default_strict_rotation_distance_limit;
	relaxed_distance_limit = k_default_relaxed_distance_limit;
	relaxed_rotation_distance_limit = k_default_relaxed_rotation_distance_limit;
	__m128 outside = _mm_set_ss(FLT_MAX);
	outside = _mm_shuffle_ps(outside, outside, k_shuffle_splat_x);
	_mm_store_ps(strict_position.m128_f32, outside);
	_mm_store_ps(relaxed_position.m128_f32, outside);
	_mm_store_ps(strict_rotation.m128_f32, _mm_setzero_ps());
	strict_rotation.m128_f32[3] = 1.0f;
	_mm_store_ps(relaxed_rotation.m128_f32, _mm_setzero_ps());
	relaxed_rotation.m128_f32[3] = 1.0f;
	// The configuration view exposes the entity's shape for the bounds query.
	update_radius_squared((c_physlib_deactivation_shape const *)((c_physlib_entity_configuration const *)entity)->collision_shape);
}

// Restores the saved limits and squared radius and resets the reference poses. The description stores the squared
// radius as the bits of a float in a long.
// @retail 0x3147c0
c_physlib_motion_deactivator::c_physlib_motion_deactivator(s_physlib_deactivation_settings const *description)
{
	strict_distance_limit = description->strict_distance_limit;
	strict_rotation_distance_limit = description->strict_rotation_distance_limit;
	relaxed_distance_limit = description->relaxed_distance_limit;
	relaxed_rotation_distance_limit = description->relaxed_rotation_distance_limit;
	__m128 outside = _mm_set_ss(FLT_MAX);
	outside = _mm_shuffle_ps(outside, outside, k_shuffle_splat_x);
	_mm_store_ps(strict_position.m128_f32, outside);
	_mm_store_ps(relaxed_position.m128_f32, outside);
	_mm_store_ps(strict_rotation.m128_f32, _mm_setzero_ps());
	strict_rotation.m128_f32[3] = 1.0f;
	_mm_store_ps(relaxed_rotation.m128_f32, _mm_setzero_ps());
	relaxed_rotation.m128_f32[3] = 1.0f;
	radius_squared = *(float const *)&description->radius_squared;
}
