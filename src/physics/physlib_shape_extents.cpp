// @flags /O2 /arch:SSE /Gr
// Estimates how far a collision shape reaches from its origin, and its smallest and largest width.
// Begin at physlib_shape_get_dimensions, the last function of the file. It calls physlib_shape_accumulate_extents,
// which follows nested transforms and collects width limits across child shapes.
// Each shape kind supplies its own estimate of the distance from the origin to its outer edge.

#include "physlib_shape_extents.h"
#include "physlib_collection_agent.h"
#include "physlib_matrix_compare.h"
#include "physlib_multisphere_triangle_geometry.h"
#include "physlib_swept_shape.h"
#include "character_physics_walking.h"

struct s_extent_shape_data
{
	void *vtable;
	long size_and_reference_count;
	long user_value;
	union { real radius; c_extent_shape *nested; } shape_parameter;
	union
	{
		__m128 corners[k_physlib_triangle_corner_count];
		__m128 ends[k_capsule_endpoint_count];
		struct
		{
			__m128 half_extents; // Half the side lengths of a box or a hull's local bounds.
			__m128 center; // Only present for a hull.
		};
		s_extent_transform transform;
	};
};

CHECK_OFFSET(s_extent_shape_data, shape_parameter, 0xc);
CHECK_OFFSET(s_extent_shape_data, transform, 0x10);
CHECK_OFFSET(s_extent_shape_data, half_extents, 0x10);
CHECK_OFFSET(s_extent_shape_data, center, 0x20);
CHECK_SIZE(s_extent_shape_data, 0x50);

// Return the length of the vector in three dimensions.
// Ignore the fourth component, even when it holds a radius.
PRIVATE __forceinline real extent_length(__m128 vector)
{
	__m128 square = _mm_mul_ps(vector, vector);
	__m128 y = _mm_shuffle_ps(square, square, k_physlib_splat_y);
	__m128 z = _mm_shuffle_ps(square, square, k_physlib_splat_z);
	__m128 sum = _mm_add_ss(z, _mm_add_ss(y, square));
	sum = _mm_sqrt_ss(sum);
	real result;
	_mm_store_ss(&result, sum);
	return result;
}

#define EXTENT_MIN(a, b) ((a) > (b) ? (b) : (a))
#define EXTENT_MAX(a, b) ((a) > (b) ? (a) : (b))

// Estimates the shape's radius from the origin and updates the width limits through nested shapes.
// A list accumulates width limits across children, but most primitives replace the previous radius.
// The final radius can therefore be smaller than an earlier child's radius.
// The radius argument is the estimate so far. An empty collection returns it unchanged.
// @retail 0x182d90
real __stdcall physlib_shape_accumulate_extents(c_extent_shape *shape, real radius,
	s_extent_transform const *transform, real *minimum, real *maximum)
{
	real result = radius;
	// The virtual interface selects the shape kind, which determines the fields after the header.
	s_extent_shape_data *data = (s_extent_shape_data *)shape;
	s_extent_transform local;
	local.columns[0] = transform->columns[0];
	local.columns[1] = transform->columns[1];
	local.columns[2] = transform->columns[2];
	local.columns[3] = transform->columns[3];
	if (shape->shape_kind() == _physlib_shape_type_transform)
	{
		s_extent_transform combined;
		combined.compose(&local, &data->transform);
		c_extent_shape *nested_shape = data->shape_parameter.nested;
		result = physlib_shape_accumulate_extents(nested_shape, radius, &combined, minimum, maximum);
	}
	else if (shape->shape_kind() == _physlib_shape_type_multisphere)
	{
		// A multisphere stores each center with its radius in the fourth component.
		// Each sphere contributes the distance from its center to the local origin plus its radius.
		// This case ignores the accumulated transform.
		for (long i = 0; i < ((s_physlib_multisphere_query_shape const *)shape)->count; i++)
		{
			__m128 const *entry = ((s_physlib_multisphere_query_shape const *)shape)->spheres + i;
			real extent = extent_length(*entry);
			extent += entry->m128_f32[3];
			if (extent > result) result = extent;
			*minimum = EXTENT_MIN(*minimum, extent * 2.0f);
			*maximum = EXTENT_MAX(*maximum, extent * 2.0f);
		}
	}
	else
	{
		// Collections can build a temporary child in the buffer for each key.
		if (shape_kind_has_collection_keys(shape->shape_kind()))
		{
			for (long key = shape->first_key(); key != NONE; key = shape->next_key(key))
			{
				__m128 buffer[k_physlib_collection_child_buffer_vectors];
				c_extent_shape *child = shape->child(key, buffer);
				result = physlib_shape_accumulate_extents(child, result, &local, minimum, maximum);
			}
		}
		// A MOPP is a tree for searching a collection. The collection supplies its dimensions.
		else if (shape->shape_kind() == _physlib_shape_type_mopp)
		{
			c_extent_shape *child = data->shape_parameter.nested;
			result = physlib_shape_accumulate_extents(child, radius, &local, minimum, maximum);
		}
		// A paired shape stores its bounding volume first and its ray target second.
		// Measure the bounding volume at offset 0xc.
		else if (shape->shape_kind() == _physlib_shape_type_bounding_volume)
		{
			c_extent_shape *child = data->shape_parameter.nested;
			result = physlib_shape_accumulate_extents(child, radius, &local, minimum, maximum);
		}
		else if (shape->shape_kind() == _physlib_shape_type_child_wrapper)
			result = physlib_shape_accumulate_extents(data->shape_parameter.nested, radius, &local, minimum, maximum);
		else if (shape->shape_kind() == _physlib_shape_type_convex_sweep)
		{
			// The swept wrapper stores its child separately from the radius at offset 0xc.
			c_extent_shape *child = (c_extent_shape *)((c_physlib_swept_shape *)shape)->child;
			result = physlib_shape_accumulate_extents(child, radius, &local, minimum, maximum);
		}
		else
		{
			switch (shape->shape_kind())
			{
			// A sphere uses its radius for the lower width limit and the diameter for the upper limit.
			case _physlib_shape_type_sphere:
				{
					result = data->shape_parameter.radius + extent_length(local.columns[3]);
					*minimum = EXTENT_MIN(*minimum, data->shape_parameter.radius);
					real width = data->shape_parameter.radius * 2.0f;
					*maximum = EXTENT_MAX(*maximum, width);
					break;
				}
			// A triangle contributes zero width, even when its vertices give it a nonzero reach.
			case _physlib_shape_type_triangle:
				{
					real extent = 0.0f;
					for (long i = 0; i < shape->vertex_count(); i++)
					{
						real length = extent_length(data->corners[i]);
						extent = EXTENT_MAX(extent, length);
					}
					result = extent_length(local.columns[3]) + extent;
					real width = 0.0f;
					*minimum = EXTENT_MIN(*minimum, width);
					*maximum = EXTENT_MAX(*maximum, width);
				}
				goto done;
			case _physlib_shape_type_box:
				{
					real extent = extent_length(data->half_extents);
					real offset = extent_length(local.columns[3]);
					real width = EXTENT_MIN(data->half_extents.m128_f32[0],
						EXTENT_MIN(data->half_extents.m128_f32[1], data->half_extents.m128_f32[2])) * 2.0f;
					result = offset + extent;
					*minimum = EXTENT_MIN(*minimum, width);
					*maximum = EXTENT_MAX(*maximum, width);
				}
				goto done;
			case _physlib_shape_type_capsule:
				{
					real shape_radius = data->shape_parameter.radius;
					real extent = extent_length(_mm_sub_ps(data->ends[0], data->ends[1]));
					real offset = extent_length(local.columns[3]);
					result = extent * 0.5f + offset + shape_radius;
					real width = shape_radius * 2.0f;
					*minimum = EXTENT_MIN(*minimum, width);
					*maximum = EXTENT_MAX(*maximum, width);
				}
				break;
			case _physlib_shape_type_convex_hull:
				{
					// The hull stores its box half extents first and its center second.
					__m128 center = data->center;
					real width = EXTENT_MIN(data->half_extents.m128_f32[0],
						EXTENT_MIN(data->half_extents.m128_f32[1], data->half_extents.m128_f32[2])) * 2.0f;
					real extent = extent_length(data->half_extents);
					real offset = extent_length(_mm_add_ps(center, local.columns[3]));
					result = offset + extent;
					*minimum = EXTENT_MIN(*minimum, width);
					*maximum = EXTENT_MAX(*maximum, width);
				}
				break;
			// A surface uses the longest full side of its local box as the width.
			// Its reach also includes the distance from the origin to the translated shape origin.
			case _physlib_shape_type_surface:
				{
					s_extent_transform identity;
					identity.columns[0] = _mm_setzero_ps();
					identity.columns[1] = _mm_setzero_ps();
					identity.columns[2] = _mm_setzero_ps();
					identity.columns[0].m128_f32[0] = 1.0f;
					identity.columns[1].m128_f32[1] = 1.0f;
					identity.columns[2].m128_f32[2] = 1.0f;
					identity.columns[3] = _mm_setzero_ps();
					s_physlib_bounds bounds;
					shape->bounds(&identity, 0.0f, &bounds);
					bounds.lower = _mm_sub_ps(bounds.upper, bounds.lower);
					real width = EXTENT_MAX(bounds.lower.m128_f32[0], EXTENT_MAX(bounds.lower.m128_f32[1], bounds.lower.m128_f32[2]));
					*minimum = EXTENT_MIN(*minimum, width);
					*maximum = EXTENT_MAX(*maximum, width);
					result = extent_length(local.columns[3]) + width;
				}
				break;
			default: __assume(0);
			}
		}
	}
done:
	return result;
}

#include "real_math_types.h"
#include <float.h>

PRIVATE __forceinline void extent_vector_set(__m128 *out, real x, real y, real z)
{
	out->m128_f32[0] = x;
	out->m128_f32[1] = y;
	out->m128_f32[2] = z;
	out->m128_f32[3] = 0.0f;
}

// Returns the estimated radius and fills in width limits starting from the identity transform.
// A list can return less than its largest child radius.
// @retail 0x182aa0
real __stdcall physlib_shape_get_dimensions(c_extent_shape *shape, real *minimum, real *maximum)
{
	s_extent_transform transform;
	extent_vector_set(&transform.columns[0], g_real_math_identity_matrix4x3->forward.i,
		g_real_math_identity_matrix4x3->forward.j, g_real_math_identity_matrix4x3->forward.k);
	extent_vector_set(&transform.columns[1], g_real_math_identity_matrix4x3->left.i,
		g_real_math_identity_matrix4x3->left.j, g_real_math_identity_matrix4x3->left.k);
	extent_vector_set(&transform.columns[2], g_real_math_identity_matrix4x3->up.i,
		g_real_math_identity_matrix4x3->up.j, g_real_math_identity_matrix4x3->up.k);
	__m128 translation;
	extent_vector_set(&translation, g_real_math_identity_matrix4x3->position.x,
		g_real_math_identity_matrix4x3->position.y, g_real_math_identity_matrix4x3->position.z);
	transform.columns[3] = translation;
	*minimum = FLT_MAX;
	*maximum = -FLT_MAX;
	return physlib_shape_accumulate_extents(shape, 0.0f, &transform, minimum, maximum);
}
