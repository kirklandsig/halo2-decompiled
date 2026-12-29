// @flags /O2 /arch:SSE /Gr
// Builds swept collision shapes to cover the space a body crosses in one tick.
// physlib_component_enable_body_sweep decides which bodies get swept shapes.
// physlib_shape_build_swept_tree builds them and sets their speed thresholds.
// Contact queries later check whether the body moves fast enough to use the sweep.
// The bounds include the body's motion at any speed while it belongs to a world.
#include "physics_model_shapes.h"
#include "base_definitions.h"
#include "physlib_shape_type_names.h"
#include "physlib_shape_extents.h"
#include "physlib_collection_agent.h"
#include "physlib_components.h"
#include "physics_allocator.h"
#include "physlib_reference.h"
#include "child_transform_placement.h"
#include <new>
#include "physlib_component_shape_sweeps.h"
#include "physlib_convex_shape_test.h"
#include "physlib_swept_shape_creation.h"
#include "impacts.h"
#include "physlib_collision_dispatch.h"
#include "port_differences.h"

enum
{
	k_maximum_swept_list_children = 32
};

class c_physlib_shape_view;

struct s_physlib_sweep_builder
{
	c_extent_shape *physlib_shape_build_swept_tree(c_extent_shape *shape, void *owner_body, real width_fraction);
};

// Builds a swept version of a body's collision shape. Rebuilding a list preserves child transforms
// but drops child filters. A bounding volume comes back unchanged without an extra reference.
// The speed threshold comes from the largest width that physlib_shape_get_dimensions estimates.
// At that speed the body crosses, in one tick, half of this width times width_fraction, plus the
// contact margin.
// @retail 0x1d7400
c_extent_shape *s_physlib_sweep_builder::physlib_shape_build_swept_tree(c_extent_shape *shape, void *owner_body, real width_fraction)
{
	c_extent_shape *result;
	real minimum_width, maximum_width;
	physlib_shape_get_dimensions(shape, &minimum_width, &maximum_width);
	real speed_threshold = (maximum_width * width_fraction * 0.5f + g_physlib_contact_margin) *
		g_game_time_globals->ticks_per_second;

	if (shape_kind_has_collection_keys(shape->shape_kind()))
	{
		c_extent_shape *children[k_maximum_swept_list_children];
		long child_count = 0;
		for (long child_key = shape->first_key(); child_key != NONE; child_key = shape->next_key(child_key))
		{
			PORT_BREAK_WITH_NOTE_IF(child_count == NUMBEROF(children),
				"this level has a moving part made of more than 32 shapes: the rest of them are left out");
			__m128 child_buffer[k_physlib_collection_child_buffer_vectors];
			c_extent_shape *child_shape = shape->child(child_key, child_buffer);
			if (child_shape->shape_kind() == _physlib_shape_type_bounding_volume)
				children[child_count] = child_shape;
			else if (child_shape->shape_kind() == _physlib_shape_type_transform)
			{
				// Test the shape inside the transform. The shape test is not inlined here, to match the original's
				// code.
#pragma inline_depth(0)
				bool is_wrapped_convex =
					physlib_shape_is_convex((c_physlib_shape_view *)((c_child_transform *)child_shape)->child);
#pragma inline_depth()
				if (is_wrapped_convex)
				{
					c_physlib_reference_counted *swept_convex_child =
						(c_physlib_reference_counted *)physlib_shape_create_swept_child(
							(long)((c_child_transform *)child_shape)->child, owner_body, speed_threshold);
					void *convex_wrapper_block =
						((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(
							sizeof(c_child_transform), k_child_transform_allocation_tag);
					c_child_transform *convex_wrapper = convex_wrapper_block ?
						new (convex_wrapper_block) c_child_transform(swept_convex_child) : NULL;
					convex_wrapper->transform = ((c_child_transform *)child_shape)->transform;
					physlib_reference_remove(swept_convex_child);
					children[child_count] = (c_extent_shape *)convex_wrapper;
				}
				else
				{
					// The recursive width query needs the child's extent methods.
					c_extent_shape *nested_shape = (c_extent_shape *)((c_child_transform *)child_shape)->child;
					// Recursion computes a new speed threshold from the nested shape's width.
					c_physlib_reference_counted *swept_nested_child =
						(c_physlib_reference_counted *)physlib_shape_build_swept_tree(nested_shape, owner_body, width_fraction);
					void *nested_wrapper_block =
						((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(
							sizeof(c_child_transform), k_child_transform_allocation_tag);
					c_child_transform *nested_wrapper = nested_wrapper_block ?
						new (nested_wrapper_block) c_child_transform(swept_nested_child) : NULL;
					nested_wrapper->transform = ((c_child_transform *)child_shape)->transform;
					physlib_reference_remove(swept_nested_child);
					children[child_count] = (c_extent_shape *)nested_wrapper;
				}
			}
			else
			{
#pragma inline_depth(0)
				bool is_child_convex = physlib_shape_is_convex((c_physlib_shape_view *)child_shape);
#pragma inline_depth()
				if (is_child_convex)
					children[child_count] = (c_extent_shape *)physlib_shape_create_swept_child(
						(long)child_shape, owner_body, speed_threshold);
				else
					children[child_count] = physlib_shape_build_swept_tree(child_shape, owner_body, width_fraction);
			}
			child_count++;
		}
		void *list_block = ((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(
			k_physics_shape_list_size, k_shape_list_allocation_tag);
		((c_physlib_reference_counted *)list_block)->allocation_size = k_physics_shape_list_size;
		result = (c_extent_shape *)new (list_block) c_physics_shape_list((c_physlib_reference_counted **)children, child_count);
		// The list holds its own references. Bounding volumes were not made here, so there is none to drop.
		for (long child_index = 0; child_index < child_count; ++child_index)
			if (children[child_index]->shape_kind() != _physlib_shape_type_bounding_volume)
				physlib_reference_remove((c_physlib_reference_counted *)children[child_index]);
	}
	else if (shape->shape_kind() == _physlib_shape_type_bounding_volume)
		result = shape;
	else if (shape->shape_kind() == _physlib_shape_type_transform)
	{
		// Outside a list, a transform wraps its child directly, without the list's convexity test.
		c_physlib_reference_counted *swept_child = (c_physlib_reference_counted *)physlib_shape_create_swept_child(
			(long)((c_child_transform *)shape)->child, owner_body, speed_threshold);
		void *wrapper_block =
			((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(
				sizeof(c_child_transform), k_child_transform_allocation_tag);
		c_child_transform *wrapper = wrapper_block ? new (wrapper_block) c_child_transform(swept_child) : NULL;
		wrapper->transform = ((c_child_transform *)shape)->transform;
		physlib_reference_remove(swept_child);
		result = (c_extent_shape *)wrapper;
	}
	else
		result = (c_extent_shape *)physlib_shape_create_swept_child((long)shape, owner_body, speed_threshold);
	return result;
}

// Enables swept collision for the body and returns the same body. Does nothing if swept collision
// is off or the body is fixed or keyframed. A keyframed body follows prescribed motion.
// Otherwise marks the component as swept and wraps the shape. A bounding volume keeps its original
// shape but still gets the component flag. The body's reference to the original shape is released
// in both cases, even though a bounding volume stays in use.
// The sweep builder that callers pass is the component itself.
// @retail 0x1d7300
c_physlib_rigid_body_view *physlib_component_enable_body_sweep(c_physlib_rigid_body_view *body,
	s_physlib_sweep_builder *component, real width_fraction)
{
	// Taking the addresses matches the original's code.
	(void)&component;
	(void)&width_fraction;
	s_physlib_sweep_builder *const *component_reference = &component;
	if (g_physlib_swept_collision_enabled &&
		body->m_motion->kind_code() != _physlib_motion_kind_fixed &&
		body->m_motion->kind_code() != _physlib_motion_kind_keyframed)
	{
		// The sweep needs the width query on the otherwise untyped shape.
		c_extent_shape *original_shape = (c_extent_shape *)body->m_collision_shape;
		c_extent_shape *swept_shape = (*component_reference)->physlib_shape_build_swept_tree(original_shape, body, width_fraction);
		physlib_reference_remove((c_physlib_reference_counted *)original_shape);
		body->m_collision_shape = swept_shape;
		((s_physlib_component *)*component_reference)->body_sweep_enabled = true;
	}
	return body;
}
