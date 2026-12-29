// @flags /O2 /Ob1 /arch:SSE /Gr
// Moves the rigid bodies of a physics component to where its object is now.
#include "object_kinds.h"
#include "base_definitions.h"
#include "physlib_components.h"
#include <math.h>
#include "vector_products.h"
#include "physlib_component_reposition.h"
#include "physlib_component_removal.h"
#include "object_memory_and_update.h"
#include "physlib_component_insertion.h"
#include "object_transforms.h"
#include "bipeds.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "object_datum.h"

#define k_component_normalize_axes 0x10000

enum
{
	_reposition_matrix_new_body = 0,
	_reposition_matrix_old_object_inverse,
	_reposition_matrix_new_object,
	_reposition_matrix_old_body,
	_reposition_matrix_old_object,
	_reposition_matrix_delta,
	k_reposition_matrix_count
};

// Brings a vector to length 1 and returns its address. One shorter than 0.0001 stays as it is.
PRIVATE __forceinline vector3f *vector3f_normalize_axis(vector3f *axis)
{
	real squared = length_sq3f(axis);
	real length = (real)sqrt(squared);
	if (!(fabs(length) < k_real_math_minimum_length))
	{
		real inverse = 1.0f / length;
		axis->i = inverse * axis->i;
		axis->j = axis->j * inverse;
		axis->k = axis->k * inverse;
	}
	return axis;
}

/* Brings the transform's forward axis to length 1 and returns its address. An axis shorter than
   0.0001 stays as it is. This is a separate function to match the original's code. */
PRIVATE __forceinline vector3f *physlib_component_normalize_forward(transform4x3f *matrix)
{
	real length = (real)sqrt(length_sq3f(&matrix->forward));
	if (!(fabs(length) < k_real_math_minimum_length))
	{
		real inverse = 1.0f / length;
		matrix->forward.i = inverse * matrix->forward.i;
		matrix->forward.j = matrix->forward.j * inverse;
		matrix->forward.k = matrix->forward.k * inverse;
	}
	return &matrix->forward;
}

// Releases the component's bodies and returns true if the component was in the world.
// Removes it from the world first if necessary. Pass the result to physlib_component_end_rebuild.
static inline bool physlib_component_begin_rebuild(s_physlib_component *component)
{
	bool was_in_world = TEST_FIELD_BIT(component->is_in_world);
	if (was_in_world)
		physlib_component_remove_from_world(component);
	physlib_component_release_bodies(component);
	return was_in_world;
}

// Puts the rebuilt component back in the world if it was there before the rebuild.
static inline void physlib_component_end_rebuild(s_physlib_component *component, bool was_in_world)
{
	if (was_in_world)
		physlib_component_add_to_world(component);
}

/* Moves the component's bodies with the object, rebuilding the component if constrained to the world.
   A lone body with no model node takes the object's transform minus any biped lunge height offset.
   Otherwise each body moves by the change in the object's transform. This keeps the bodies in the
   same poses relative to one another. Moving a fixed body can discard contacts and impacts. */
// @retail 0x1d3fc0
void __stdcall physlib_component_reposition_bodies(long component_index, s_physlib_component *component)
{
	real lunge_offset;
	transform4x3f matrices[k_reposition_matrix_count];
	if (TEST_FIELD_BIT(component->is_constrained_to_world))
	{
		bool was_in_world = physlib_component_begin_rebuild(component);
		object_refresh_nodes_and_bounds(component->object_index);
		physlib_component_build_for_object(component_index);
		physlib_component_end_rebuild(component, was_in_world);
	}
	else if (TEST_FIELD_BIT(component->is_single_root_body))
	{
		object_compute_world_transform(component->object_index, &matrices[_reposition_matrix_new_body]);
		s_object_header_datum *object_headers = (s_object_header_datum *)g_object_headers->data;
		if (((1 << object_headers[component->object_index & k_record_pool_index_mask].type) & k_object_biped_flag) &&
			biped_get_lunge_height_offset(component->object_index, &lunge_offset))
			matrices[_reposition_matrix_new_body].position.z -= lunge_offset;
		physlib_component_rigid_body_matrix_set(0, component, &matrices[_reposition_matrix_new_body]);
	}
	else
	{
		physlib_component_object_matrix_get(component, &matrices[_reposition_matrix_old_object]);
		object_compute_world_transform(component->object_index, &matrices[_reposition_matrix_new_object]);
		matrix4x3_invert(&matrices[_reposition_matrix_old_object], &matrices[_reposition_matrix_old_object_inverse]);
		matrix4x3_concatenate(&matrices[_reposition_matrix_new_object],
			&matrices[_reposition_matrix_old_object_inverse], &matrices[_reposition_matrix_delta]);

		for (long body_index = 0; body_index < component->rigid_bodies.size; ++body_index)
		{
			component->rigid_body_matrix_get(body_index, &matrices[_reposition_matrix_old_body]);
			matrix4x3_concatenate(&matrices[_reposition_matrix_delta],
				&matrices[_reposition_matrix_old_body], &matrices[_reposition_matrix_new_body]);

			// Make the axes perpendicular and of length 1 again, except on the first move after the flag was
			// cleared. This branch sets the flag after the loop. object_copy_physics_motion clears it while
			// any of the bodies is active. Remove the forward component of up, then rebuild left.
			// The order of the axis calculations matches the original's code.
			if (component->flags & k_component_normalize_axes)
			{
				vector3f *forward = physlib_component_normalize_forward(&matrices[_reposition_matrix_new_body]);
				vector3f *up = vector3f_normalize_axis(&matrices[_reposition_matrix_new_body].up);
				real projection = forward->i * up->i + (forward->j * up->j + forward->k * up->k);
				up->i -= forward->i * projection;
				up->j -= forward->j * projection;
				up->k -= matrices[_reposition_matrix_new_body].forward.k * projection;
				vector3f_normalize_axis(up);
				cross3f(up, forward, &matrices[_reposition_matrix_new_body].left);
				vector3f_normalize_axis(&matrices[_reposition_matrix_new_body].left);
			}
			physlib_component_rigid_body_matrix_set(body_index, component, &matrices[_reposition_matrix_new_body]);
		}
		component->flags |= k_component_normalize_axes;
	}
}
