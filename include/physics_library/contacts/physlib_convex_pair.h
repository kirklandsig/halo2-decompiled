/* A pair of convex shapes keeps its closest features (vertices, edges or faces), a separating plane and up to four contacts.
   The pair agent stores this state between queries. Near the end, physlib_convex_query_cached_contact
   uses the motion of both bodies to decide when to search again.
   A swept shape extends by one step of its body's motion when the body exceeds the speed threshold and
   physlib_entity_can_sweep allows it. The sweep offset is that displacement in the shape's own frame.
   A swept pair also updates each shape's sweep
   offset and discards the saved gap while either shape sweeps and when the last sweep stops. */

#ifndef PHYSLIB_CONVEX_PAIR_H
#define PHYSLIB_CONVEX_PAIR_H

#include "physlib_transform_agent.h"
#include "pair_agent_base.h"
#include "physlib_convex_search.h"
#include "physlib_contact_manifold.h"
#include "physlib_timer_marks.h"
#include "physlib_query_transform.h"

#define k_physlib_separation_tolerance_scale 1.1f

/* A splat repeats one coordinate. The pair orders take two coordinates from each input.
   Selecting even and odd lanes from these pairs puts one coordinate of each vector together. */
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
class c_physlib_pair_support_shape
{
public:
	// Only type is called through this view. The first five names mark inherited virtual table positions.
	virtual void destroy() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual long type() const { return 0; }

	// Bits 0 to 14 hold the allocation size in bytes, bit 15 marks a registered name
	// and the high half holds the reference count.
	long size_and_reference_count;
	long user_value;
	float radius;
};

/* The query links each child shape back to the body that supplied it. */
struct s_physlib_convex_query_body
{
	c_physlib_pair_support_shape const *shape;
	long key; // Child key in the parent shape
	s_physlib_query_placement const *placement;
	s_physlib_convex_query_body const *parent;
};

/* The collector receives each pair that the penetration test reports. */
class c_physlib_convex_penetration_collector
{
public:
	virtual void unused_deleting_destructor() {}
	virtual void add_pair(s_physlib_convex_query_body const *first_body,
		s_physlib_convex_query_body const *second_body) {}
};

struct s_physlib_convex_contact;
struct s_physlib_convex_contact_candidate;

/* The agent returns true here when it filled in a contact candidate. */
struct s_physlib_convex_contact_result
{
	bool value;

	s_physlib_convex_contact_result(bool found)
	{
		value = found;
	}
};

/* The agent keeps the pair's search state and contacts between steps. The first three lanes of
   separation hold the world normal. The fourth holds the gap left before the next search. */
class c_physlib_convex_pair_agent : public c_physlib_pair_agent_with_contact_manager
{
public:
	s_physlib_convex_search_state state;
	union /* one field, read as two types to match the original's code */
	{
		long contact_count;
		int contact_count_int;
	};
	char unknown1c[0x20 - 0x1c];
	union
	{
		__m128 separation;
		struct
		{
			float normal[k_physlib_contact_coordinates];
			float separation_distance;
		};
	};
	s_physlib_contact_manifold_point points[k_physlib_pair_manifold_capacity];

	c_physlib_convex_pair_agent(s_physlib_transform_agent_side const *first,
		s_physlib_transform_agent_side const *second, long contact_owner);

	/* Reports overlap for a nonzero search status or a gap below zero. The input is unused. */
	virtual void physlib_convex_cached_penetrations(s_physlib_convex_query_body const *first_body,
		s_physlib_convex_query_body const *second_body, void const *input,
		c_physlib_convex_penetration_collector *collector);

	/* Sends the point on the second surface to the collector when the gap is below tolerance. */
	virtual void physlib_convex_cached_closest_points(s_physlib_convex_query_body const *first_body,
		s_physlib_convex_query_body const *second_body, void const *input, void *collector);

	/* Sweeps the first body past the second. The first collector gets the fraction of the sweep
	   at impact. The optional second collector gets the nearest starting contact and its signed
	   separation if that separation is below the input's tolerance. */
	virtual void cast_pair(void const *first_body, void const *second_body, void const *input, void *hit_collector,
		void *start_collector);

	/* Updates the saved contacts and reports the survivors in world space. A contact found by the search
	   updates a saved point near it, or else the contact manager is asked for a new ID.
	   Drops points at least 0.001 world units deeper than the found contact. A miss releases all saved IDs. */
	virtual void process_contacts(s_physlib_convex_query_body const *first_body,
		s_physlib_convex_query_body const *second_body, void const *input, void *out);

	/* Returns the contact IDs to the owner and frees this agent. */
	virtual void release_contacts();

	/* Reports that this agent uses the original body order. */
	virtual void is_swapped(bool *result) { *result = false; }
	virtual void update_filter(void const *first_body, void const *second_body, void const *input)
	{
		ignore_filter_change(first_body, second_body, input);
	}

	/* Fills in out and returns true if the search finds a surface gap below tolerance.
	   Returns false if motion leaves a positive cached gap, the search fails or the gap
	   is at or above tolerance. */
	virtual s_physlib_convex_contact_result find_contact(s_physlib_convex_query_body const *first_body,
		s_physlib_convex_query_body const *second_body, void const *input, s_physlib_convex_contact_candidate *out);

	/* Updates the saved contacts and reports the survivors. Swept pairs call this base
	   implementation after updating both sweep offsets. */
	void physlib_convex_update_contacts(s_physlib_convex_query_body const *first_body,
		s_physlib_convex_query_body const *second_body, void const *input, void *out)
	{
		c_physlib_convex_pair_agent::process_contacts(first_body, second_body, input, out);
	}

	s_physlib_convex_contact_result physlib_convex_find_contact(s_physlib_convex_query_body const *first_body,
		s_physlib_convex_query_body const *second_body, void const *input, s_physlib_convex_contact_candidate *out)
	{
		return c_physlib_convex_pair_agent::find_contact(first_body, second_body, input, out);
	}

private:
	enum { k_destroy_free_memory_flag = 1 };

	/* Destroys the agent. If the low bit is set, it also frees the agent's storage. */
	void destroy(unsigned int flags)
	{
		if (flags & (long)k_destroy_free_memory_flag)
			delete this;
		else
			this->~c_physlib_convex_pair_agent();
	}
};

/* A swept pair restarts the search while either side sweeps and when the last sweep stops.
   Each restart discards the cached gap. A change of moving sides also prevents saving a new gap
   for that query only. */
class c_physlib_swept_pair_agent : public c_physlib_convex_pair_agent
{
public:
	long moving_sides; // Bit 0 for the first shape, bit 1 for the second
	char unknownf4[0x100 - 0xf4];

	__forceinline c_physlib_swept_pair_agent(s_physlib_transform_agent_side const *first,
		s_physlib_transform_agent_side const *second, long contact_owner) :
		c_physlib_convex_pair_agent(first, second, contact_owner)
	{
		moving_sides = 0;
	}

	/* Fills in out and returns true if the search finds a surface gap below tolerance.
	   Updates the sweep offsets before testing the gap. Restores the caller's separation setting. */
	virtual s_physlib_convex_contact_result find_contact(s_physlib_convex_query_body const *first_body,
		s_physlib_convex_query_body const *second_body, void const *input_,
		s_physlib_convex_contact_candidate *out);

	/* Applies the same sweep rules before refreshing the saved contacts. */
	virtual void process_contacts(s_physlib_convex_query_body const *first_body,
		s_physlib_convex_query_body const *second_body, void const *input_, void *out);
};

/* The search packs the separating normal and signed distance into one vector.
   physlib_convex_extract_contact reverses the normal and keeps the distance. */
struct s_physlib_separating_plane;

/* The search returns the point and normal in the first shape's frame. */
struct s_physlib_convex_contact
{
	__m128 normal;
	__m128 point;
	float distance; // Signed gap in world units. Extraction omits both radii. The queries then subtract them.
	float weight; // First shape's share of the world point. A lone vertex on the first shape wins ties.
};

/* Reads the closest features from the search workspace. first_point and second_vertex_in_first_frame
   are a[0] and b[0] in s_physlib_convex_search_features. Both use the first shape's coordinates. */
class c_physlib_convex_contact_builder
{
public:
	long first_vertex_count;
	long second_vertex_count;
	char previous_b_options_and_side[0x18];
	__m128 first_point;
	char other_vertices_a_and_source_a[0x70];
	__m128 second_vertex_in_first_frame;
	char other_vertices_b_source_b_and_normal[0x80];
	__m128 closest_point_on_first_edge;

	void physlib_convex_extract_contact(void *unused, s_physlib_separating_plane *plane,
		s_physlib_convex_contact *out) const;
};

CHECK_OFFSET(c_physlib_convex_contact_builder, first_point, 0x20);
CHECK_OFFSET(c_physlib_convex_contact_builder, second_vertex_in_first_frame, 0xa0);
CHECK_OFFSET(c_physlib_convex_contact_builder, closest_point_on_first_edge, 0x130);
CHECK_SIZE(c_physlib_convex_contact_builder, 0x140);

/* The collector receives the world point with the surface separation in its fourth lane. */
struct s_physlib_convex_closest_contact
{
	__m128 point;
	__m128 normal;
	s_physlib_convex_query_body const *first_body;
	s_physlib_convex_query_body const *second_body;
};

/* The caller supplies a collector for contacts within tolerance. */
class c_physlib_convex_contact_collector
{
public:
	virtual void unused_deleting_destructor() {}
	virtual void add_contact(s_physlib_convex_closest_contact const *contact) {}
};

/* A one-time closest point query compares the signed surface distance with this tolerance. */
struct s_physlib_convex_query_input
{
	long dispatcher;
	long filter;
	float tolerance; // World units
};

/* Copies the scalar to all four lanes for vector arithmetic. */
inline __m128 physlib_convex_pair_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_pair_shuffle_splat_x);
}

/* The inverse transform expresses the surface point in the second shape's frame. */
struct s_physlib_local_contact_point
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

/* Rotates and translates a local point into the destination frame. */
__forceinline __m128 physlib_convex_transform_point(c_query_transform const *matrix, __m128 const &point)
{
	__m128 z = _mm_add_ps(_mm_mul_ps(matrix->axes[2], _mm_shuffle_ps(point, point, k_pair_shuffle_splat_z)),
		matrix->position);
	__m128 y = _mm_mul_ps(matrix->axes[1], _mm_shuffle_ps(point, point, k_pair_shuffle_splat_y));
	__m128 x = _mm_mul_ps(matrix->axes[0], _mm_shuffle_ps(point, point, k_pair_shuffle_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

/* Moves the point by the signed distance along the given direction. */
inline void physlib_convex_offset_contact_point(__m128 *value, float distance, __m128 const *direction)
{
	*value = _mm_add_ps(*value, _mm_mul_ps(physlib_convex_pair_splat(distance), *direction));
}

/* On a hit, found holds the first surface point and normal in the first shape's frame.
   The candidate also keeps the second surface point in its own frame and the normal in world space. */
struct s_physlib_convex_contact_candidate
{
	s_physlib_convex_contact found;
	__m128 local_point_b;
	s_physlib_turned_direction normal;
};

/* The pair agent's contact query adds keep_separation to the fields of s_physlib_convex_query_input.
   The agent saves a new gap only if *keep_separation is true. */
struct s_physlib_convex_motion_input
{
	long dispatcher;
	long filter;
	float tolerance; // World units
	bool const *keep_separation;
};

/* Returns true if the search finds a surface gap strictly below tolerance.
   The test subtracts relative travel along the cached normal and both rotational sweep distances
   from the cached gap. Each previous center holds its body's sweep distance in the fourth lane.
   A positive remainder skips the search. A hit saves the second surface point in its own frame.
   On a miss with no stored contacts, the pair can cache the normal and gap after allowing
   for 1.1 times the contact tolerance. */
__forceinline s_physlib_convex_contact_result physlib_convex_query_cached_contact(c_physlib_convex_pair_agent *pair,
	s_physlib_convex_query_body const *first_body, s_physlib_convex_query_body const *second_body, void const *input_,
	s_physlib_convex_contact_candidate *out)
{
	s_physlib_convex_motion_input const *input = (s_physlib_convex_motion_input const *)input_;
	c_physlib_pair_support_shape const *first = first_body->shape;
	c_physlib_pair_support_shape const *second = second_body->shape;
	// This first test reads separation_distance through the vector. Using the scalar member
	// here changes the generated code in all three callers.
	if (pair->separation.m128_f32[3] > 0.0f)
	{
		physlib_timer_try_append("StTim");
		__m128 const moved = _mm_mul_ps(_mm_sub_ps(
			_mm_sub_ps(second_body->placement->current_center, second_body->placement->previous_center),
			_mm_sub_ps(first_body->placement->current_center, first_body->placement->previous_center)),
			pair->separation);
		float along;
		_mm_store_ss(&along, _mm_add_ss(
			_mm_shuffle_ps(moved, moved, k_pair_shuffle_splat_z),
			_mm_add_ss(_mm_shuffle_ps(moved, moved, k_pair_shuffle_splat_y), moved)));
		pair->separation_distance -= second_body->placement->previous_center.m128_f32[3]
			+ first_body->placement->previous_center.m128_f32[3] + along;
		if (pair->separation_distance > 0.0f)
		{
			return s_physlib_convex_contact_result(false);
		}
	}

	// A fresh search measures the distance between features before the two radii are subtracted.
	physlib_timer_try_append("StGsk");
	{
		c_query_transform transform;
		transform.inverse_product(&first_body->placement->transform, &second_body->placement->transform);
		{
			c_physlib_convex_feature_search search;
			search.skips_penetration_search = false;
			s_physlib_convex_search_result closest;
			if (search.physlib_convex_find_closest_features(first, second, &transform, &pair->state,
				&closest) != _convex_search_result_ok)
			{
				return s_physlib_convex_contact_result(false);
			}
			// The builder reads the workspace directly and treats the result vector as a plane.
			((c_physlib_convex_contact_builder const *)&search)->physlib_convex_extract_contact(
				&pair->state, (s_physlib_separating_plane *)&closest, &out->found);
		}
		s_physlib_turned_direction *normal = &out->normal;
		normal->rotate(&first_body->placement->transform, &out->found.normal);
		float const distance = out->found.distance - first->radius - second->radius;
		out->found.distance = distance;
		if (distance < input->tolerance)
		{
			physlib_convex_offset_contact_point(&out->found.point, -first->radius, &out->found.normal);
			__m128 const surface = _mm_add_ps(out->found.point,
				_mm_mul_ps(physlib_convex_pair_splat(-distance), out->found.normal));
			s_physlib_local_contact_point local;
			local.inverse_transform(&transform, surface);
			out->local_point_b = local.value;
			return s_physlib_convex_contact_result(true);
		}
		if (pair->contact_count == 0 && *input->keep_separation)
		{
			pair->separation = normal->value;
			pair->separation_distance = distance - input->tolerance * k_physlib_separation_tolerance_scale;
		}
		return s_physlib_convex_contact_result(false);
	}
}

#endif
