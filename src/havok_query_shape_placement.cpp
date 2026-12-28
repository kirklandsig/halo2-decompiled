// @flags /O2 /GL- /GX
// Placed query shapes store their collision settings and pose together. Moving a shape refreshes
// its bounds and the list of objects it overlaps. The broad phase finds candidate overlaps
// by comparing those bounds before testing the shapes themselves.
// The first function is not part of a placed shape. It is the c_havok_world_shape_owner constructor
// that physics entities such as rigid bodies use (havok_entity_lifetime.cpp). Placed shapes are
// built through c_havok_world_object instead.

#include "placed_query_shape.h"
#include "havok_shape_owner.h"
#include "havok_components.h"
#include "sphere_box_contact.h"

// Clearing the sign bit in each lane gives the absolute differences between coordinates.
extern __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[k_havok_matrix_lane_count];
#define havok_vector_absolute_mask g_havok_vector_absolute_value_mask

// Initializes a world object with the shape, broad phase type, filter and properties from
// the description. If a shape is present, the owner takes a reference and releases it on destruction.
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

// Returns true if no rotation entry or translation coordinate differs by more than the tolerance.
// Each comparison ignores the fourth lane.
// @retail 0x312630
s_havok_bool_result s_havok_query_transform::equal_within(s_havok_query_transform const &other, float tolerance) const
{
	return s_havok_bool_result(rotation.equal_within(other.rotation, tolerance).value &&
		(_mm_movemask_ps(_mm_cmplt_ps(_mm_set1_ps(tolerance), _mm_and_ps(_mm_sub_ps(translation, other.translation),
		*(__m128 const *)havok_vector_absolute_mask))) & k_havok_vector_xyz_mask) == 0);
}

// Copies the collision shape, broad phase type, filter, properties and pose into the description.
// The caller supplies an empty list because the world object appends its properties.
// @retail 0x3126b0
void c_havok_placed_query_shape::havok_query_shape_get_description(s_havok_placed_shape_description *description) const
{
	((c_havok_object_property_view const *)this)->havok_world_object_get_description(description);
	description->transform.rotation.column[0] = transform.rotation.column[0];
	description->transform.rotation.column[1] = transform.rotation.column[1];
	description->transform.rotation.column[2] = transform.rotation.column[2];
	description->transform.translation = transform.translation;
}

// Sets the query shape's pose and updates its bounds and overlaps in the broad phase.
// The shape must belong to a world, whose collision tolerance expands the bounds.
// @retail 0x3126f0
void c_havok_placed_query_shape::query_shape_set_transform(hkTransform const &transform)
{
	c_havok_placed_query_shape *self = this;
	// The shape reads the same four vectors as the transform copied into the volume.
	s_havok_query_transform const &placement = (s_havok_query_transform const &)transform;
	((hkTransform &)self->transform).set(transform);
	s_havok_query_volume_bounds bounds;
	((c_havok_query_volume_shape *)self->body.shape)->get_bounds(placement,
		((s_havok_volume_overlap_world *)self->world)->tolerance->value, &bounds);
	self->havok_volume_update_overlaps(&bounds);
}

// Computes the query shape's bounds at its current pose. The shape must belong to a world,
// whose collision tolerance expands the bounds.
// @retail 0x312760
void c_havok_placed_query_shape::havok_query_shape_get_bounds(s_havok_query_volume_bounds *bounds_out) const
{
	((c_havok_query_volume_shape *)body.shape)->get_bounds(transform,
		((s_havok_volume_overlap_world *)world)->tolerance->value, bounds_out);
}
