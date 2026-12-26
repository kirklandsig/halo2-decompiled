/* A pair of convex shapes keeps its closest features, a separating plane and up to four contacts.
   The agent uses the motion of both bodies to decide when to search again. */

#ifndef HAVOK_CONVEX_PAIR_H
#define HAVOK_CONVEX_PAIR_H

#include "havok_transform_agent.h"
#include "pair_agent_base.h"
#include "havok_convex_search.h"
#include "havok_contact_manifold.h"
#include "havok_timer_marks.h"
#include "havok_query_transform.h"

#define k_havok_separation_tolerance_scale 1.1f

enum
{
	k_pair_shuffle_splat_x = 0x00,
	k_pair_shuffle_splat_y = 0x55,
	k_pair_shuffle_splat_z = 0xaa,
	k_pair_shuffle_xy_pair = 0x44,
	k_pair_shuffle_zw_pair = 0xee,
	k_pair_shuffle_even_lanes = 0x88,
	k_pair_shuffle_odd_lanes = 0xdd
};

/* The search uses the rounded shape's radius to turn feature distances into surface distances. */
class c_havok_pair_support_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() const { return 0; }

	long size_and_reference_count; // Allocation size in the low half, reference count in the high half
	long user_value;
	float radius;
};

struct s_havok_pair_search_triangle;

/* The pair stores vertex IDs from the first shape followed by those from the second. Unused IDs
   start at 0xffff. The search reads and writes both counts as bytes. */
struct s_havok_convex_search_state
{
	unsigned short first_id;
	unsigned short second_id;
	unsigned short third_id;
	unsigned short fourth_id;
	bool first_count;
	unsigned char second_count;

	/* A limit of -1 lets the search add vertices without checking this shape's count. */
	signed char first_vertex_limit;
	signed char second_vertex_limit;

	/* Seeds one support vertex per shape. The transform takes the second shape into the first frame. */
	void start(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second,
		c_query_transform const *transform);

	/* Seeds the first support vertex and all three triangle corners. Corner IDs are byte offsets. */
	void havok_convex_start_triangle_search(c_havok_pair_support_shape const *first,
		s_havok_pair_search_triangle const *triangle, c_query_transform const *transform);
};

/* The body's motion supplies two world centers and the current shape transform. */
struct s_havok_convex_body_placement
{
	__m128 previous_position; // Fourth lane holds the distance swept by rotation
	__m128 current_position; // Fourth lane holds the sweep fraction
	c_query_transform transform;
};

/* The query links each child shape back to the body that supplied it. */
struct s_havok_convex_query_body
{
	c_havok_pair_support_shape const *shape;
	long key; // Child key in the parent shape
	s_havok_convex_body_placement const *placement;
	s_havok_convex_query_body const *parent;
};

/* The collector receives each pair that the penetration test reports. */
class c_havok_convex_penetration_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_convex_query_body const *first_body,
		s_havok_convex_query_body const *second_body) {}
};

struct s_havok_convex_contact;
struct s_havok_convex_contact_candidate;

/* The agent returns true here when it filled in a contact candidate. */
struct s_havok_convex_contact_result
{
	bool value;

	s_havok_convex_contact_result(bool found)
	{
		value = found;
	}
};

/* The agent keeps the pair's search state and contacts between steps. The first three lanes of
   separation hold the world normal. The fourth holds the gap left before the next search. */
class c_havok_convex_pair_agent : public c_valued_pair_query
{
public:
	s_havok_convex_search_state state;
	union
	{
		long contact_count;
		int count;
	};
	char unknown1c[0x20 - 0x1c];
	union
	{
		__m128 separation;
		struct
		{
			float normal[k_havok_contact_coordinates];
			float separation_distance;
		};
	};
	union
	{
		s_havok_contact_manifold_point points[k_havok_pair_manifold_capacity];
		s_havok_contact_manifold_point entries[k_havok_pair_manifold_capacity];
	};

	c_havok_convex_pair_agent(s_havok_transform_agent_side const *first,
		s_havok_transform_agent_side const *second, long contact_owner);

	/* Reports overlap for a nonzero search status or a gap below zero. The input is unused. */
	virtual void havok_convex_cached_penetrations(s_havok_convex_query_body const *first_body,
		s_havok_convex_query_body const *second_body, void const *input,
		c_havok_convex_penetration_collector *collector);

	/* Sends the point on the second surface to the collector when the gap is below tolerance. */
	virtual void havok_convex_cached_closest_points(s_havok_convex_query_body const *first_body,
		s_havok_convex_query_body const *second_body, void const *input, void *collector);

	/* Sweeps the first body past the second. The first collector gets the fraction of the sweep
	   at impact. The optional second collector gets starting contacts with their signed separations. */
	virtual void cast_pair(void const *first_body, void const *second_body, void const *input, void *collector,
		void *second_collector);

	/* Offers the candidate to the contact manager, then reports surviving contacts in world space.
	   Drops points at least 0.001 world units deeper than the candidate. A miss releases all saved IDs. */
	virtual void process_contacts(s_havok_convex_query_body const *first_body,
		s_havok_convex_query_body const *second_body, void const *input, void *out);

	/* Returns the contact IDs to the owner and frees this agent. */
	virtual void release_contacts();

	virtual void query(bool *result) { *result = false; }
	virtual void update_filter(void const *first_body, void const *second_body, void const *input)
	{
		callback_ignore_three_arguments(first_body, second_body, input);
	}

	/* Returns false for a positive cached gap, a failed search or a separation at or above tolerance. */
	virtual s_havok_convex_contact_result find_contact(s_havok_convex_query_body const *first_body,
		s_havok_convex_query_body const *second_body, void const *input, s_havok_convex_contact_candidate *out);

	/* Swept pairs call these base implementations after updating the two sweep offsets. */
	void havok_convex_update_contacts(s_havok_convex_query_body const *first_body,
		s_havok_convex_query_body const *second_body, void const *input, void *out)
	{
		c_havok_convex_pair_agent::process_contacts(first_body, second_body, input, out);
	}

	s_havok_convex_contact_result havok_convex_find_contact(s_havok_convex_query_body const *first_body,
		s_havok_convex_query_body const *second_body, void const *input, s_havok_convex_contact_candidate *out)
	{
		return c_havok_convex_pair_agent::find_contact(first_body, second_body, input, out);
	}

private:
	enum { k_destroy_free_memory_flag = 1 };

	/* The low bit requests that destruction also free the agent's storage. */
	void destroy(unsigned int flags)
	{
		if (flags & (long)k_destroy_free_memory_flag)
			delete this;
		else
			this->~c_havok_convex_pair_agent();
	}
};

/* A swept pair restarts the search while either side sweeps and when the last sweep stops.
   Each restart discards the cached gap. A change of moving sides also prevents saving a new gap
   for that query only. */
class c_havok_swept_pair_agent : public c_havok_convex_pair_agent
{
public:
	union
	{
		long moving;
		long moving_sides; // Bit 0 for the first shape, bit 1 for the second
	};
	char unknownf4[0x100 - 0xf4];

	__forceinline c_havok_swept_pair_agent(s_havok_transform_agent_side const *first,
		s_havok_transform_agent_side const *second, long contact_owner) :
		c_havok_convex_pair_agent(first, second, contact_owner)
	{
		moving_sides = 0;
	}

	/* Updates the sweep offsets before testing the gap. Restores the caller's separation setting. */
	virtual s_havok_convex_contact_result find_contact(s_havok_convex_query_body const *first_body,
		s_havok_convex_query_body const *second_body, void const *input_,
		s_havok_convex_contact_candidate *out);

	/* Applies the same sweep rules before refreshing the saved contacts. */
	virtual void process_contacts(s_havok_convex_query_body const *first_body,
		s_havok_convex_query_body const *second_body, void const *input_, void *out);
};

/* The search packs the separating normal and signed distance into one vector.
   havok_convex_extract_contact reverses the normal and keeps the distance. */
struct s_havok_separating_plane;

/* The search returns the point and normal in the first shape's frame. */
struct s_havok_convex_contact
{
	__m128 normal;
	__m128 point;
	float distance; // Signed gap in world units, before radius adjustment on extraction
	float weight; // First shape's share of the world point. A lone vertex on the first shape wins ties.
};

/* Reads the closest features from the search workspace. */
class c_havok_convex_contact_builder
{
public:
	void havok_convex_extract_contact(void *unused, s_havok_separating_plane *plane,
		s_havok_convex_contact *out) const;
};

/* The collector receives the world point with the surface separation in its fourth lane. */
struct s_havok_convex_closest_contact
{
	__m128 point;
	__m128 normal;
	s_havok_convex_query_body const *first_body;
	s_havok_convex_query_body const *second_body;
};

/* The caller supplies a collector for contacts within tolerance. */
class c_havok_convex_contact_collector
{
public:
	virtual void slot_0() {}
	virtual void add_contact(s_havok_convex_closest_contact const *contact) {}
};

/* A one-time closest point query compares the signed surface distance with this tolerance. */
struct s_havok_convex_query_input
{
	long dispatcher;
	long filter;
	float tolerance; // World units
};

inline __m128 havok_convex_pair_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_pair_shuffle_splat_x);
}

/* The inverse transform expresses the surface point in the second shape's frame. */
struct s_havok_local_contact_point
{
	__m128 value;

	__forceinline void inverse_transform(c_query_transform const *matrix, __m128 const &point)
	{
		__m128 d = _mm_sub_ps(point, matrix->position);
		__m128 c0 = matrix->axes[0];
		__m128 c1 = matrix->axes[1];
		__m128 c2 = matrix->axes[2];
		__m128 t0 = _mm_shuffle_ps(c0, c1, k_pair_shuffle_xy_pair);
		__m128 t2 = _mm_shuffle_ps(c0, c1, k_pair_shuffle_zw_pair);
		__m128 t1 = _mm_shuffle_ps(c2, c2, k_pair_shuffle_xy_pair);
		__m128 t3 = _mm_shuffle_ps(c2, c2, k_pair_shuffle_zw_pair);
		__m128 row_0 = _mm_shuffle_ps(t0, t1, k_pair_shuffle_even_lanes);
		__m128 row_1 = _mm_shuffle_ps(t0, t1, k_pair_shuffle_odd_lanes);
		__m128 r2 = _mm_shuffle_ps(t2, t3, k_pair_shuffle_even_lanes);
		value = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(row_0, _mm_shuffle_ps(d, d, k_pair_shuffle_splat_x)),
			_mm_mul_ps(row_1, _mm_shuffle_ps(d, d, k_pair_shuffle_splat_y))),
			_mm_mul_ps(r2, _mm_shuffle_ps(d, d, k_pair_shuffle_splat_z)));
	}
};

__forceinline __m128 havok_convex_transform_point(c_query_transform const *matrix, __m128 const &point)
{
	__m128 z = _mm_add_ps(_mm_mul_ps(matrix->axes[2], _mm_shuffle_ps(point, point, k_pair_shuffle_splat_z)),
		matrix->position);
	__m128 y = _mm_mul_ps(matrix->axes[1], _mm_shuffle_ps(point, point, k_pair_shuffle_splat_y));
	__m128 x = _mm_mul_ps(matrix->axes[0], _mm_shuffle_ps(point, point, k_pair_shuffle_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

inline void havok_convex_offset_contact_point(__m128 *value, float distance, __m128 const *direction)
{
	*value = _mm_add_ps(*value, _mm_mul_ps(havok_convex_pair_splat(distance), *direction));
}

/* On a hit, found holds the first surface point and normal in the first shape's frame.
   The candidate also keeps the second surface point in its own frame and the normal in world space. */
struct s_havok_convex_contact_candidate
{
	s_havok_convex_contact found;
	__m128 local_point;
	s_havok_turned_direction normal;
};

/* The pair also consults the caller's switch before saving a gap for the next step. */
struct s_havok_convex_motion_input
{
	long dispatcher;
	long filter;
	float tolerance; // World units
	bool const *keep_separation;
};

/* Skip the search while relative motion leaves a positive gap along the cached normal.
   On a hit, keep the surface point in the second shape's frame. On a miss with no stored contacts,
   the pair can cache the normal and gap after allowing for 1.1 times the contact tolerance. */
__forceinline s_havok_convex_contact_result havok_convex_query_cached_contact(c_havok_convex_pair_agent *pair,
	s_havok_convex_query_body const *first_body, s_havok_convex_query_body const *second_body, void const *input_,
	s_havok_convex_contact_candidate *out)
{
	s_havok_convex_motion_input const *input = (s_havok_convex_motion_input const *)input_;
	c_havok_pair_support_shape const *first = first_body->shape;
	c_havok_pair_support_shape const *second = second_body->shape;
	if (pair->separation.m128_f32[3] > 0.0f)
	{
		havok_timer_try_append("StTim");
		__m128 const moved = _mm_mul_ps(_mm_sub_ps(
			_mm_sub_ps(second_body->placement->current_position, second_body->placement->previous_position),
			_mm_sub_ps(first_body->placement->current_position, first_body->placement->previous_position)),
			pair->separation);
		float along;
		_mm_store_ss(&along, _mm_add_ss(
			_mm_shuffle_ps(moved, moved, k_pair_shuffle_splat_z),
			_mm_add_ss(_mm_shuffle_ps(moved, moved, k_pair_shuffle_splat_y), moved)));
		pair->separation.m128_f32[3] -= second_body->placement->previous_position.m128_f32[3]
			+ first_body->placement->previous_position.m128_f32[3] + along;
		if (pair->separation.m128_f32[3] > 0.0f)
		{
			return s_havok_convex_contact_result(false);
		}
	}
	havok_timer_try_append("StGsk");
	{
		c_query_transform transform;
		transform.inverse_product(&first_body->placement->transform, &second_body->placement->transform);
		{
			c_havok_convex_feature_search search;
			search.skips_penetration_search = false;
			s_havok_convex_search_result closest;
			if (search.havok_convex_find_closest_features(first, second, &transform, &pair->state,
				&closest) != 0)
			{
				return s_havok_convex_contact_result(false);
			}
			((c_havok_convex_contact_builder const *)&search)->havok_convex_extract_contact(
				&pair->state, (s_havok_separating_plane *)&closest, &out->found);
		}
		s_havok_turned_direction *normal = &out->normal;
		normal->rotate(&first_body->placement->transform, &out->found.normal);
		float const distance = out->found.distance - first->radius - second->radius;
		out->found.distance = distance;
		if (distance < input->tolerance)
		{
			havok_convex_offset_contact_point(&out->found.point, -first->radius, &out->found.normal);
			__m128 const surface = _mm_add_ps(out->found.point,
				_mm_mul_ps(havok_convex_pair_splat(-distance), out->found.normal));
			s_havok_local_contact_point local;
			local.inverse_transform(&transform, surface);
			out->local_point = local.value;
			return s_havok_convex_contact_result(true);
		}
		if (pair->contact_count == 0 && *input->keep_separation)
		{
			pair->separation = normal->value;
			pair->separation.m128_f32[3] = distance - input->tolerance * k_havok_separation_tolerance_scale;
		}
		return s_havok_convex_contact_result(false);
	}
}

#endif
