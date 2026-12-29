// @flags /O2 /Ob1 /Gr
/* Answers questions about an object: the matrix of a node, whether the object or a parent is hidden,
   and the location and velocities of its topmost parent. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_queries.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "physlib_components.h"

// Looks up a live header without checking whether the slot has been reused.
static inline s_object_header_datum *object_query_header(long object_index)
{
	return (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
}

// Returns the world transform of a valid node, as a pointer into the live object.
// The object stores the array offset in bytes.
// @retail 0xb8bd0
transform4x3f *object_node_transform(long object_index, short node_index)
{
	s_object_common_datum *object = object_query_header(object_index)->object;
	return (transform4x3f *)((byte *)object + object->node_matrices_offset) + node_index;
}

// Returns true if the object or any of its ancestors is hidden or marked for deletion.
// @retail 0xb9ce0
bool object_or_parent_hidden(long object_index)
{
	do
	{
		s_object_header_datum *header = object_query_header(object_index);
		s_object_common_datum *object = header->object;
		if ((header->flags & k_object_header_pending_deletion) ||
			(object->object_flags & (1 << _object_hidden_bit)))
		{
			return true;
		}
		object_index = object->parent_index;
	} while (object_index != NONE);

	return false;
}

// Copies the location of an object's topmost parent. It returns the pointer it was given to match the
// original's code.
// @retail 0xba300
s_location *object_get_root_location(long object_index, s_location *location)
{
	long root_index = NONE;

	while (object_index != NONE)
	{
		root_index = object_index;
		object_index = object_query_header(object_index)->object->parent_index;
	}
	*location = object_query_header(root_index)->object->location;
	return location;
}

// Writes the root object's linear and angular velocities to the requested outputs.
// With a valid main rigid body, it reads that body's velocities or writes zero vectors if the root
// is stationary. Without a valid body, it uses the root's stored velocities even at rest.
// Either output may be null.
// @retail 0xba1d0
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity)
{
	long root_index = NONE;

	while (object_index != NONE)
	{
		root_index = object_index;
		object_index = object_query_header(object_index)->object->parent_index;
	}

	s_object_common_datum *object = object_query_header(root_index)->object;
	if (object->physlib_component_index != NONE)
	{
		s_physlib_component *component = &((s_physlib_component *)g_physlib_components->data)[
			object->physlib_component_index & k_record_pool_index_mask];
		// Keep the validity test here so the compiler can use the body index directly.
		long rigid_body_index = component->main_rigid_body_index >= 0 &&
			component->main_rigid_body_index < component->rigid_bodies.size
			? (short)component->main_rigid_body_index : (short)NONE;

		if (rigid_body_index != NONE)
		{
			bool stationary = TEST_FIELD_BIT(object->motion_state_flags & k_motion_at_rest);

			if (linear_velocity)
			{
				if (stationary)
				{
					*linear_velocity = *g_real_math_zero_vector3d;
				}
				else
				{
					physlib_component_rigid_body_linear_velocity_get(component, rigid_body_index, linear_velocity);
				}
			}
			if (angular_velocity)
			{
				if (stationary)
				{
					*angular_velocity = *g_real_math_zero_vector3d;
				}
				else
				{
					physlib_component_rigid_body_angular_velocity_get(component, rigid_body_index, angular_velocity);
				}
			}
			return;
		}
	}

	if (linear_velocity)
	{
		*linear_velocity = object->linear_velocity;
	}
	if (angular_velocity)
	{
		*angular_velocity = object->angular_velocity;
	}
}
