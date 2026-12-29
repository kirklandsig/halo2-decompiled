// @flags /O2 /GL- /GX
// Placed query volumes store their collision settings and pose together. Moving a volume refreshes
// its bounds and the list of objects it overlaps. The broad phase finds candidate overlaps
// by comparing those bounds before testing the shapes themselves.
// The first function is not part of a placed volume. It is the c_physlib_world_shape_owner constructor
// that physics entities such as rigid bodies use (physlib_entity_lifetime.cpp). Placed volumes are
// built through c_physlib_world_object instead.

#include "placed_query_shape.h"
#include "physlib_shape_owner.h"
#include "physlib_components.h"
#include "sphere_box_contact.h"

// Clearing the sign bit in each lane gives the absolute differences between coordinates.
extern __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[k_physlib_matrix_lane_count];
#define physlib_vector_absolute_mask g_physlib_vector_absolute_value_mask

// Initializes a world object with the shape, broad phase type, filter and properties from
// the description. If a shape is present, the owner takes a reference and releases it on destruction.
// @retail 0x312590
c_physlib_world_shape_owner::c_physlib_world_shape_owner(s_physlib_world_object_description const *description)
	: world(0), collidable((c_physlib_referenced_object *)description->collision_shape, (signed char)description->broadphase_type)
{
	collidable.owner = this;
	if (collidable.body.shape)
	{
		collidable.body.shape->reference_count++;
	}
	((c_physlib_object_property_view *)this)->physlib_world_object_apply_properties(description);
}

// Returns true if no rotation entry or translation coordinate differs by more than the tolerance.
// Each comparison ignores the fourth lane.
// @retail 0x312630
s_physlib_bool_result s_physlib_query_transform::equal_within(s_physlib_query_transform const &other,
	float tolerance) const
{
	return s_physlib_bool_result(rotation.equal_within(other.rotation, tolerance).value &&
		(_mm_movemask_ps(_mm_cmplt_ps(_mm_set1_ps(tolerance), _mm_and_ps(_mm_sub_ps(translation, other.translation),
		*(__m128 const *)physlib_vector_absolute_mask))) & k_physlib_vector_xyz_mask) == 0);
}

// Copies the collision shape, broad phase type, filter, properties and pose into the description.
// The caller supplies an empty list because the world object appends its properties.
// @retail 0x3126b0
void c_physlib_placed_query_volume::physlib_query_shape_get_description(s_physlib_placed_shape_description *description) const
{
	((c_physlib_object_property_view const *)this)->physlib_world_object_get_description(description);
	description->transform.rotation.column[0] = transform.rotation.column[0];
	description->transform.rotation.column[1] = transform.rotation.column[1];
	description->transform.rotation.column[2] = transform.rotation.column[2];
	description->transform.translation = transform.translation;
}

// Sets the volume's pose and updates its bounds and overlaps in the broad phase.
// The volume must belong to a world, whose collision tolerance expands the bounds.
// @retail 0x3126f0
void c_physlib_placed_query_volume::query_shape_set_transform(s_physlib_pose const &transform)
{
	c_physlib_placed_query_volume *self = this;
	// The shape reads the same four vectors as the transform copied into the volume.
	s_physlib_query_transform const &placement = (s_physlib_query_transform const &)transform;
	((s_physlib_pose &)self->transform).set(transform);
	s_physlib_query_volume_bounds bounds;
	((c_physlib_query_volume_shape *)self->body.shape)->get_bounds(placement,
		((s_physlib_volume_overlap_world *)self->world)->tolerance->value, &bounds);
	self->physlib_volume_update_overlaps(&bounds);
}

// Computes the volume's bounds at its current pose. The volume must belong to a world,
// whose collision tolerance expands the bounds.
// @retail 0x312760
void c_physlib_placed_query_volume::physlib_query_shape_get_bounds(s_physlib_query_volume_bounds *bounds_out) const
{
	((c_physlib_query_volume_shape *)body.shape)->get_bounds(transform,
		((s_physlib_volume_overlap_world *)world)->tolerance->value, bounds_out);
}
