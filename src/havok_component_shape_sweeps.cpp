// @flags /O2 /arch:SSE /Gr
// The game wraps moving bodies in swept shapes whose bounds follow the motion of the body.
#include "physics_model_shapes.h"
#include "base_definitions.h"
#include "havok_shape_type_names.h"
#include "havok_shape_extents.h"
#include "havok_components.h"
#include "havok_reference.h"
#include "child_transform_placement.h"
#include <new>
#include "havok_component_shape_sweeps.h"
#include "havok_convex_shape_test.h"
#include "havok_swept_shape_creation.h"
#include "impacts.h"
#include "havok_collision_dispatch.h"

#define k_component_swept_shapes_flag 0x10

enum
{
	_motion_kind_fixed = 7
};

enum
{
	k_physics_shape_list_size = 0x38,
	k_maximum_swept_list_children = 32,
	k_child_shape_buffer_quads = 16
};

struct s_extent_bounds
{
	__m128 lower;
	__m128 upper;
};

class c_extent_shape
{
public:
	virtual void slot0() {}
	virtual void slot1() {}
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual long shape_kind() { return 0; }
	virtual void bounds(s_extent_transform const *transform, real tolerance, s_extent_bounds *result) {}
	virtual void slot7() {}
	virtual void slot8() {}
	virtual void slot9() {}
	virtual void slot10() {}
	virtual long first_key() { return NONE; }
	virtual long next_key(long key) { return NONE; }
	virtual c_extent_shape *child(long key, void *buffer) { return 0; }
	virtual void slot14() {}
	virtual long vertex_count() { return 0; }
};

class c_havok_block_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *allocate_block(long size, long category) = 0;
};

class c_physics_shape_list
{
public:
	c_physics_shape_list(c_havok_reference_counted **shapes, long count);
};
class hkShape;

// Sweeps query the child as an extent shape before wrapping it in another c_child_transform.
struct s_havok_transformed_child
{
	byte field_0[0xc];
	c_extent_shape *child;
	hkTransform transform;
};

struct s_havok_sweep_builder
{
	c_extent_shape *havok_shape_build_swept_tree(c_extent_shape *shape, void *owner_body, real width_fraction);
};

// Rebuilds lists with swept children, preserving transforms but dropping child filters.
// Returns a bounding volume unchanged without taking a reference.
// The threshold speed covers half the upper width limit scaled by width_fraction, plus the
// contact margin, in one tick.
// @retail 0x1d7400
c_extent_shape *s_havok_sweep_builder::havok_shape_build_swept_tree(c_extent_shape *shape, void *owner_body, real width_fraction)
{
	c_extent_shape *result;
	real minimum_width, maximum_width;
	havok_shape_get_dimensions(shape, &minimum_width, &maximum_width);
	real speed_threshold = (maximum_width * width_fraction * 0.5f + g_havok_contact_margin) *
		g_game_time_globals->ticks_per_second;

	if (shape_kind_is_list(shape->shape_kind()))
	{
		c_extent_shape *children[k_maximum_swept_list_children];
		long child_count = 0;
		for (long child_key = shape->first_key(); child_key != NONE; child_key = shape->next_key(child_key))
		{
			__m128 child_buffer[k_child_shape_buffer_quads];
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
						((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(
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
						((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(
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
		void *list_block = ((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(k_physics_shape_list_size, 0x22);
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
			((c_havok_block_allocator *)g_havok_memory_allocator)->allocate_block(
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

struct s_havok_sweep_body_view
{
	byte field_0[0xc];
	c_extent_shape *collision_shape;
	byte field_10[0x2c];
	c_havok_body_motion_state *movement_state;
};

// Marks the component as swept and wraps the body's shape unless it is a bounding volume.
// Swept collision must be on. Keyframed and fixed bodies are skipped.
// The sweep builder that callers pass is the component itself.
// @retail 0x1d7300
s_havok_sweep_body_view *havok_component_enable_body_sweep(s_havok_sweep_body_view *body, s_havok_sweep_builder *component, real width_fraction)
{
	// Taking the addresses matches the original's code.
	(void)&component;
	(void)&width_fraction;
	s_havok_sweep_builder *const *component_reference = &component;
	if (g_havok_swept_collision_enabled &&
		body->movement_state->kind_code() != _motion_kind_fixed &&
		body->movement_state->kind_code() != _havok_motion_kind_keyframed)
	{
		c_extent_shape *original_shape = body->collision_shape;
		c_extent_shape *swept_shape = (*component_reference)->havok_shape_build_swept_tree(original_shape, body, width_fraction);
		havok_reference_remove((c_havok_reference_counted *)original_shape);
		body->collision_shape = swept_shape;
		((s_havok_component *)*component_reference)->flags |= k_component_swept_shapes_flag;
	}
	return body;
}
