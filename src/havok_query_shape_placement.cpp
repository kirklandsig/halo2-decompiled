// @flags /O2 /GL- /GX
// Placed query shapes store their collision settings and pose together. Moving a shape refreshes
// its bounds and the list of objects it overlaps.

#include "placed_query_shape.h"
#include "havok_shape_owner.h"
#include "havok_components.h"

// Clearing the sign bit in each lane gives the absolute differences between coordinates.
extern __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4];
#define havok_vector_absolute_mask g_havok_vector_absolute_value_mask

// The owner takes a reference to the collision shape and releases it on destruction.
// @retail 0x312590
c_havok_world_shape_owner::c_havok_world_shape_owner(s_havok_world_object_description const *description)
	: world(0), collidable((c_havok_referenced_object *)description->collision_shape, (signed char)description->broadphase_type)
{
	collidable.owner = this;
	if (collidable.body.shape)
	{
		collidable.body.shape->reference_count++;
	}
	((c_havok_object_property_view *)this)->havok_world_object_apply_properties(description);
}

// Compare the rotation and each translation coordinate separately. Ignore the fourth lane.
// @retail 0x312630
s_havok_matrix_comparison_result s_havok_query_transform::equal_within(s_havok_query_transform const &other, float tolerance) const
{
	return s_havok_matrix_comparison_result(rotation.equal_within(other.rotation, tolerance).value &&
		(_mm_movemask_ps(_mm_cmplt_ps(_mm_set1_ps(tolerance), _mm_and_ps(_mm_sub_ps(translation, other.translation),
		*(__m128 const *)havok_vector_absolute_mask))) & 7) == 0);
}

// Start with an empty property list because the world object appends its properties.
// @retail 0x3126b0
void c_havok_placed_query_shape::havok_query_shape_get_description(s_havok_placed_shape_description *description) const
{
	((c_havok_object_property_view const *)this)->havok_world_object_get_description(description);
	description->transform.rotation.column[0] = transform.rotation.column[0];
	description->transform.rotation.column[1] = transform.rotation.column[1];
	description->transform.rotation.column[2] = transform.rotation.column[2];
	description->transform.translation = transform.translation;
}

// Here the rigid body pointer refers to a placed query shape. The shape must belong to a world
// because the new bounds include that world's collision tolerance.
// @retail 0x3126f0
void hkRigidBody::pose_write(hkTransform const &transform)
{
	c_havok_placed_query_shape *self = (c_havok_placed_query_shape *)this;
	s_havok_query_transform const &placement = (s_havok_query_transform const &)transform;
	((hkTransform &)self->transform).set(transform);
	s_havok_query_volume_bounds bounds;
	((c_havok_query_volume_shape *)self->body.shape)->get_bounds(placement, ((s_havok_volume_overlap_world *)self->owning_simulation)->tolerance->value, &bounds);
	self->havok_volume_update_overlaps(&bounds);
}

// The bounds include the world's collision tolerance.
// @retail 0x312760
void c_havok_placed_query_shape::havok_query_shape_get_bounds(s_havok_query_volume_bounds *bounds_out) const
{
	((c_havok_query_volume_shape *)body.shape)->get_bounds(transform, ((s_havok_volume_overlap_world *)owning_simulation)->tolerance->value, bounds_out);
}
