// @flags /O2 /arch:SSE /Gr
// The game wraps moving bodies in swept shapes whose bounds follow the motion of the body.
// havok_component_enable_body_sweep decides which bodies need the test.
// havok_shape_build_swept_tree wraps their shapes to cover the space crossed in one tick.
#include "physics_model_shapes.h"
#include "base_definitions.h"
#include "havok_shape_type_names.h"
#include "havok_shape_extents.h"
#include "havok_collection_agent.h"
#include "havok_components.h"
#include "physics_allocator.h"
#include "havok_reference.h"
#include "child_transform_placement.h"
#include <new>
#include "havok_component_shape_sweeps.h"
#include "havok_convex_shape_test.h"
#include "havok_swept_shape_creation.h"
#include "impacts.h"
#include "havok_collision_dispatch.h"
#if GAME_BUILD
#include "game_notes.h"
#endif

#define k_component_swept_shapes_flag 0x10

enum
{
	k_maximum_swept_list_children = 32
};

class hkShape;

// Sweeps query the child as an extent shape before wrapping it in another c_child_transform.
struct s_havok_transformed_child
{
	byte reference_header_and_user_value[0xc];
	c_extent_shape *child;
	hkTransform transform;
};

struct s_havok_sweep_builder
{
	c_extent_shape *havok_shape_build_swept_tree(c_extent_shape *shape, void *owner_body, real width_fraction);
};

// Builds a swept version of a body's collision shape. Rebuilding a list preserves child transforms
// but drops child filters. A bounding volume comes back unchanged without an extra reference.
// The speed threshold covers half the scaled upper width limit plus the contact margin in one tick.
// @retail 0x1d7400
c_extent_shape *s_havok_sweep_builder::havok_shape_build_swept_tree(c_extent_shape *shape, void *owner_body, real width_fraction)
{
	c_extent_shape *result;
	real minimum_width, maximum_width;
	havok_shape_get_dimensions(shape, &minimum_width, &maximum_width);
	real speed_threshold = (maximum_width * width_fraction * 0.5f + g_havok_contact_margin) *
		g_game_time_globals->ticks_per_second;

	if (shape_kind_has_collection_keys(shape->shape_kind()))
	{
		c_extent_shape *children[k_maximum_swept_list_children];
		long child_count = 0;
		for (long child_key = shape->first_key(); child_key != NONE; child_key = shape->next_key(child_key))
		{
#if GAME_BUILD /* The console writes the 33rd shape past the end of children. */
			if (child_count == NUMBEROF(children))
			{
				port_game_note("this level has a moving part made of more than 32 shapes: the rest of them are left out");
				break;
			}
#endif
			__m128 child_buffer[k_havok_collection_child_buffer_vectors];
			c_extent_shape *child_shape = shape->child(child_key, child_buffer);
			if (child_shape->shape_kind() == _havok_shape_type_bounding_volume)
				children[child_count] = child_shape;
			else if (child_shape->shape_kind() == _havok_shape_type_transform)
			{
				// Test the shape inside the transform. The shape test is not inlined here, to match the original's
				// code.
#pragma inline_depth(0)
				bool is_wrapped_convex = havok_shape_is_convex((hkShape *)((s_havok_transformed_child *)child_shape)->child);
#pragma inline_depth()
				if (is_wrapped_convex)
				{
					c_havok_reference_counted *swept_convex_child =
						(c_havok_reference_counted *)havok_shape_create_swept_child(
							(long)((s_havok_transformed_child *)child_shape)->child, owner_body, speed_threshold);
					void *convex_wrapper_block =
						((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(
							sizeof(c_child_transform), k_child_transform_allocation_tag);
					c_child_transform *convex_wrapper = convex_wrapper_block ?
						new (convex_wrapper_block) c_child_transform(swept_convex_child) : NULL;
					convex_wrapper->transform = ((s_havok_transformed_child *)child_shape)->transform;
					havok_reference_remove(swept_convex_child);
					children[child_count] = (c_extent_shape *)convex_wrapper;
				}
				else
				{
					c_extent_shape *nested_shape = ((s_havok_transformed_child *)child_shape)->child;
					// Recursion computes a new speed threshold from the nested shape's width.
					c_havok_reference_counted *swept_nested_child =
						(c_havok_reference_counted *)havok_shape_build_swept_tree(nested_shape, owner_body, width_fraction);
					void *nested_wrapper_block =
						((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(
							sizeof(c_child_transform), k_child_transform_allocation_tag);
					c_child_transform *nested_wrapper = nested_wrapper_block ?
						new (nested_wrapper_block) c_child_transform(swept_nested_child) : NULL;
					nested_wrapper->transform = ((s_havok_transformed_child *)child_shape)->transform;
					havok_reference_remove(swept_nested_child);
					children[child_count] = (c_extent_shape *)nested_wrapper;
				}
			}
			else
			{
#pragma inline_depth(0)
				bool is_child_convex = havok_shape_is_convex((hkShape *)child_shape);
#pragma inline_depth()
				if (is_child_convex)
					children[child_count] = (c_extent_shape *)havok_shape_create_swept_child(
						(long)child_shape, owner_body, speed_threshold);
				else
					children[child_count] = havok_shape_build_swept_tree(child_shape, owner_body, width_fraction);
			}
			child_count++;
		}
		void *list_block = ((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(
			k_physics_shape_list_size, k_shape_list_allocation_tag);
		((c_havok_reference_counted *)list_block)->allocation_size = k_physics_shape_list_size;
		result = (c_extent_shape *)new (list_block) c_physics_shape_list((c_havok_reference_counted **)children, child_count);
		// The list holds its own references. Bounding volumes were not made here, so there is none to drop.
		for (long child_index = 0; child_index < child_count; ++child_index)
			if (children[child_index]->shape_kind() != _havok_shape_type_bounding_volume)
				havok_reference_remove((c_havok_reference_counted *)children[child_index]);
	}
	else if (shape->shape_kind() == _havok_shape_type_bounding_volume)
		result = shape;
	else if (shape->shape_kind() == _havok_shape_type_transform)
	{
		// Outside a list, a transform wraps its child directly, without the list's convexity test.
		c_havok_reference_counted *swept_child = (c_havok_reference_counted *)havok_shape_create_swept_child(
			(long)((s_havok_transformed_child *)shape)->child, owner_body, speed_threshold);
		void *wrapper_block =
			((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(
				sizeof(c_child_transform), k_child_transform_allocation_tag);
		c_child_transform *wrapper = wrapper_block ? new (wrapper_block) c_child_transform(swept_child) : NULL;
		wrapper->transform = ((s_havok_transformed_child *)shape)->transform;
		havok_reference_remove(swept_child);
		result = (c_extent_shape *)wrapper;
	}
	else
		result = (c_extent_shape *)havok_shape_create_swept_child((long)shape, owner_body, speed_threshold);
	return result;
}

// Enables swept collision for the body and returns the same body. Does nothing if swept collision
// is off or the body is fixed or keyframed. A keyframed body follows prescribed motion.
// Otherwise marks the component as swept and wraps the shape. A bounding volume keeps its
// original shape but still gets the component flag.
// The sweep builder that callers pass is the component itself.
// @retail 0x1d7300
hkRigidBody *havok_component_enable_body_sweep(hkRigidBody *body, s_havok_sweep_builder *component, real width_fraction)
{
	// Taking the addresses matches the original's code.
	(void)&component;
	(void)&width_fraction;
	s_havok_sweep_builder *const *component_reference = &component;
	if (g_havok_swept_collision_enabled &&
		body->m_motion->kind_code() != _havok_motion_kind_fixed &&
		body->m_motion->kind_code() != _havok_motion_kind_keyframed)
	{
		// The sweep needs the width query on the otherwise untyped shape.
		c_extent_shape *original_shape = (c_extent_shape *)body->m_collision_shape;
		c_extent_shape *swept_shape = (*component_reference)->havok_shape_build_swept_tree(original_shape, body, width_fraction);
		havok_reference_remove((c_havok_reference_counted *)original_shape);
		body->m_collision_shape = swept_shape;
		((s_havok_component *)*component_reference)->flags |= k_component_swept_shapes_flag;
	}
	return body;
}
