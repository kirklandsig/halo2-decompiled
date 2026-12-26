// @flags /O2 /arch:SSE /Gr
// Shape measurements follow nested transforms and collect width limits across child shapes.
// Each shape kind supplies its own estimate of the distance from the origin to its outer edge.

#include "havok_shape_extents.h"
#include "havok_swept_shape.h"
#include "character_physics_walking.h"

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

struct s_extent_shape_data
{
	void *vtable;
	byte field_4[8];
	union { real radius; long count; c_extent_shape *nested; } shape_parameter;
	__m128 vectors[4];
};

PRIVATE __forceinline real extent_length(__m128 vector)
{
	__m128 square = _mm_mul_ps(vector, vector);
	__m128 y = _mm_shuffle_ps(square, square, 0x55);
	__m128 z = _mm_shuffle_ps(square, square, 0xaa);
	__m128 sum = _mm_add_ss(z, _mm_add_ss(y, square));
	sum = _mm_sqrt_ss(sum);
	real result;
	_mm_store_ss(&result, sum);
	return result;
}

#define EXTENT_MIN(a, b) ((a) > (b) ? (b) : (a))
#define EXTENT_MAX(a, b) ((a) > (b) ? (a) : (b))

// A list passes each child the radius returned by the previous one. Most primitive shapes
// replace that radius, so the final result can be smaller than an earlier child's radius.
// Kinds 4 through 9 are sphere, triangle, box, capsule, hull and multisphere.
// Kinds 19, 20, 21 and 23 are tree, wrapper, transform and swept shape.
// The width limits accumulate across children even when a child replaces the radius.
// @retail 0x182d90
real __stdcall havok_shape_accumulate_extents(c_extent_shape *shape, real radius,
	s_extent_transform const *transform, real *minimum, real *maximum)
{
	real result = radius;
	s_extent_shape_data *data = (s_extent_shape_data *)shape;
	s_extent_transform local;
	local.columns[0] = transform->columns[0];
	local.columns[1] = transform->columns[1];
	local.columns[2] = transform->columns[2];
	local.columns[3] = transform->columns[3];
	if (shape->shape_kind() == 21)
	{
		s_extent_transform combined;
		combined.compose(&local, (s_extent_transform *)data->vectors);
		c_extent_shape *nested_shape = data->shape_parameter.nested;
		result = havok_shape_accumulate_extents(nested_shape, radius, &combined, minimum, maximum);
	}
	else if (shape->shape_kind() == 9)
	{
		// Each entry adds its fourth component to the local distance from the origin.
		// This case ignores the accumulated transform.
		for (long i = 0; i < data->shape_parameter.count; i++)
		{
			__m128 const *entry = data->vectors + i;
			real extent = extent_length(*entry);
			extent += entry->m128_f32[3];
			if (extent > result) result = extent;
			*minimum = EXTENT_MIN(*minimum, extent * 2.0f);
			*maximum = EXTENT_MAX(*maximum, extent * 2.0f);
		}
	}
	else
	{
		if (shape_kind_is_list(shape->shape_kind()))
		{
			for (long key = shape->first_key(); key != NONE; key = shape->next_key(key))
			{
				__m128 buffer[16];
				c_extent_shape *child = shape->child(key, buffer);
				result = havok_shape_accumulate_extents(child, result, &local, minimum, maximum);
			}
		}
		else if (shape->shape_kind() == 19)
		{
			c_extent_shape *child = data->shape_parameter.nested;
			result = havok_shape_accumulate_extents(child, radius, &local, minimum, maximum);
		}
		// A paired shape stores its bounding volume first and its ray target second.
		// Measure the bounding volume at offset 0xc.
		else if (shape->shape_kind() == 17)
		{
			c_extent_shape *child = data->shape_parameter.nested;
			result = havok_shape_accumulate_extents(child, radius, &local, minimum, maximum);
		}
		else if (shape->shape_kind() == 20)
			result = havok_shape_accumulate_extents(data->shape_parameter.nested, radius, &local, minimum, maximum);
		else if (shape->shape_kind() == 23)
		{
			c_extent_shape *child = (c_extent_shape *)((c_havok_swept_shape *)shape)->child;
			result = havok_shape_accumulate_extents(child, radius, &local, minimum, maximum);
		}
		else
		{
			switch (shape->shape_kind())
			{
			// Kind 4 uses the radius for the lower width limit and the diameter for the upper limit.
			case 4:
				{
					result = data->shape_parameter.radius + extent_length(local.columns[3]);
					*minimum = EXTENT_MIN(*minimum, data->shape_parameter.radius);
					real width = data->shape_parameter.radius * 2.0f;
					*maximum = EXTENT_MAX(*maximum, width);
					break;
				}
			// A triangle contributes zero width, even when its vertices give it a nonzero reach.
			case 5:
				{
					real extent = 0.0f;
					for (long i = 0; i < shape->vertex_count(); i++)
					{
						real length = extent_length(data->vectors[i]);
						extent = EXTENT_MAX(extent, length);
					}
					result = extent_length(local.columns[3]) + extent;
					real width = 0.0f;
					*minimum = EXTENT_MIN(*minimum, width);
					*maximum = EXTENT_MAX(*maximum, width);
				}
				goto done;
			case 6:
				{
					real extent = extent_length(data->vectors[0]);
					real offset = extent_length(local.columns[3]);
					real width = EXTENT_MIN(data->vectors[0].m128_f32[0],
						EXTENT_MIN(data->vectors[0].m128_f32[1], data->vectors[0].m128_f32[2])) * 2.0f;
					result = offset + extent;
					*minimum = EXTENT_MIN(*minimum, width);
					*maximum = EXTENT_MAX(*maximum, width);
				}
				goto done;
			case 7:
				{
					real shape_radius = data->shape_parameter.radius;
					real extent = extent_length(_mm_sub_ps(data->vectors[0], data->vectors[1]));
					real offset = extent_length(local.columns[3]);
					result = extent * 0.5f + offset + shape_radius;
					real width = shape_radius * 2.0f;
					*minimum = EXTENT_MIN(*minimum, width);
					*maximum = EXTENT_MAX(*maximum, width);
				}
				break;
			case 8:
				{
					// The hull stores its box half extents first and its center second.
					__m128 center = data->vectors[1];
					real width = EXTENT_MIN(data->vectors[0].m128_f32[0],
						EXTENT_MIN(data->vectors[0].m128_f32[1], data->vectors[0].m128_f32[2])) * 2.0f;
					real extent = extent_length(data->vectors[0]);
					real offset = extent_length(_mm_add_ps(center, local.columns[3]));
					result = offset + extent;
					*minimum = EXTENT_MIN(*minimum, width);
					*maximum = EXTENT_MAX(*maximum, width);
				}
				break;
			// Kind 24 uses the longest full side of its local box as the width.
			// Its reach also includes the distance from the origin to the translated shape origin.
			case 24:
				{
					s_extent_transform identity;
					identity.columns[0] = _mm_setzero_ps();
					identity.columns[1] = _mm_setzero_ps();
					identity.columns[2] = _mm_setzero_ps();
					identity.columns[0].m128_f32[0] = 1.0f;
					identity.columns[1].m128_f32[1] = 1.0f;
					identity.columns[2].m128_f32[2] = 1.0f;
					identity.columns[3] = _mm_setzero_ps();
					s_extent_bounds bounds;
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
real __stdcall havok_shape_get_dimensions(c_extent_shape *shape, real *minimum, real *maximum)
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
	return havok_shape_accumulate_extents(shape, 0.0f, &transform, minimum, maximum);
}
