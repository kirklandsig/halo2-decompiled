// @flags /O2 /GL- /GX
// Havok tests convex pairs for overlap and reports contacts within the query tolerance.
// A pair agent is the object that keeps what is known of two shapes from one call to the next, here the state of the
// search and the contacts. The two free query functions work without an agent and start a fresh search each time.
// havok_timer_try_append leaves marks for measuring time (havok_timer_marks.h).

#include "havok_convex_pair.h"
#include "havok_shape_type_names.h"
#include "havok_timer_marks.h"
#include "havok_convex_pair_queries.h"
#include "havok_contact_manifold_insertion.h"
#include "havok_contact_manifold_refresh.h"

#define k_contact_depth_margin 0.001f

// Creates the agent that keeps the pair's search state. The collision input is unused.
// @retail 0x2ee390
void *__cdecl havok_convex_agent_create(long first_side, long second_side, long collision_input, long contact_owner)
{
	return new c_havok_convex_pair_agent((s_havok_transform_agent_side const *)first_side,
		(s_havok_transform_agent_side const *)second_side, contact_owner);
}

// Reuses the pair's search state. The search leaves out both radii and skips the penetration test.
// It reports the pair to the collector if the search finds no clear separation or the distance is less
// than the sum of the two radii.
// @retail 0x2ee3f0
void c_havok_convex_pair_agent::havok_convex_cached_penetrations(s_havok_convex_query_body const *first_body, s_havok_convex_query_body const *second_body, void const *input, c_havok_convex_penetration_collector *collector)
{
	havok_timer_try_append("TtGsk");
	c_havok_pair_support_shape const *first_shape = first_body->shape;
	c_havok_pair_support_shape const *second_shape = second_body->shape;
	c_query_transform transform;
	transform.inverse_product(&first_body->placement->transform, &second_body->placement->transform);
	c_havok_convex_feature_search search;
	search.skips_penetration_search = true;
	s_havok_convex_search_result closest;
	int status = search.havok_convex_find_closest_features(first_shape, second_shape, &transform, &state, &closest);
	havok_timer_try_append("Et");
	if (status == _convex_search_result_ok)
	{
		if (closest.normal_and_distance.m128_f32[3] - first_shape->radius - second_shape->radius < 0.0f)
		{
			collector->add_pair(first_body, second_body);
		}
	}
	else
	{
		collector->add_pair(first_body, second_body);
	}
}

// Reports the pair to the collector if the two shapes overlap, without an agent. This starts a fresh search, using
// all three corners if the second shape is a triangle.
// @retail 0x2ee500
void __cdecl havok_convex_query_penetrations(void const *first_side, void const *second_side, void const *input, void *collector_raw)
{
	s_havok_convex_query_body const *first_body = (s_havok_convex_query_body const *)first_side;
	s_havok_convex_query_body const *second_body = (s_havok_convex_query_body const *)second_side;
	c_havok_convex_penetration_collector *collector = (c_havok_convex_penetration_collector *)collector_raw;
	havok_timer_try_append("TtGsk");
	c_havok_pair_support_shape const *first_shape = first_body->shape;
	c_havok_pair_support_shape const *second_shape = second_body->shape;
	c_query_transform transform;
	transform.inverse_product(&first_body->placement->transform, &second_body->placement->transform);
	s_havok_convex_search_state state;
	if (second_shape->type() == _havok_shape_type_triangle)
	{
		state.havok_convex_start_triangle_search(first_shape, (s_havok_pair_search_triangle const *)second_shape, &transform);
	}
	else
	{
		state.start(first_shape, second_shape, &transform);
	}
	c_havok_convex_feature_search search;
	search.skips_penetration_search = true;
	s_havok_convex_search_result closest;
	int status = search.havok_convex_find_closest_features(first_shape, second_shape, &transform, &state, &closest);
	havok_timer_try_append("Et");
	if (status != _convex_search_result_ok ||
		closest.normal_and_distance.m128_f32[3] - first_shape->radius - second_shape->radius < 0.0f)
	{
		collector->add_pair(first_body, second_body);
	}
}

// Fills in out and returns true if the gap between the two surfaces is below the input's tolerance. The search is
// skipped, and the answer is false, while the bodies' motion leaves a positive gap along the cached normal.
// @retail 0x2ee610
s_havok_convex_contact_result c_havok_convex_pair_agent::find_contact(s_havok_convex_query_body const *first_body, s_havok_convex_query_body const *second_body, void const *input, s_havok_convex_contact_candidate *out)
{
	return havok_convex_query_cached_contact(this, first_body, second_body, input, out);
}

// Finds the closest points of the two shapes without an agent. If the surfaces are within tolerance, both radii
// included, the collector gets the point on the second surface and the contact normal in world coordinates.
// @retail 0x2ee8b0
void __cdecl havok_convex_query_closest_points(void const *first_side, void const *second_side, void const *input, void *collector)
{
	havok_timer_try_append("LtGsk");
	s_havok_convex_query_body const *first_body = (s_havok_convex_query_body const *)first_side;
	s_havok_convex_query_body const *second_body = (s_havok_convex_query_body const *)second_side;
	c_havok_pair_support_shape const *first_shape = first_body->shape;
	c_havok_pair_support_shape const *second_shape = second_body->shape;
	s_havok_convex_contact_candidate candidate;
	c_query_transform transform;
	transform.inverse_product(&first_body->placement->transform, &second_body->placement->transform);
	s_havok_convex_search_state state;
	if (second_shape->type() == _havok_shape_type_triangle)
	{
		state.havok_convex_start_triangle_search(first_shape, (s_havok_pair_search_triangle const *)second_shape, &transform);
	}
	else
	{
		state.start(first_shape, second_shape, &transform);
	}
	first_shape = first_body->shape;
	second_shape = second_body->shape;
	c_havok_convex_feature_search search;
	search.skips_penetration_search = false;
	{
		s_havok_convex_search_result closest;
		if (search.havok_convex_find_closest_features(first_shape, second_shape, &transform, &state, &closest)
			== _convex_search_result_ok)
		{
			((c_havok_convex_contact_builder const *)&search)->havok_convex_extract_contact(
				&state, (s_havok_separating_plane *)&closest, &candidate.found);
			candidate.normal.rotate(&first_body->placement->transform, &candidate.found.normal);
			float const distance = candidate.found.distance - first_shape->radius - second_shape->radius;
			candidate.found.distance = distance;
			if (distance < ((s_havok_convex_query_input const *)input)->tolerance)
			{
				// Move to the first surface, then across the signed gap to the second.
				// Both points are still in the first shape's frame.
				candidate.found.point = _mm_add_ps(candidate.found.point,
					_mm_mul_ps(havok_convex_pair_splat(-first_shape->radius), candidate.found.normal));
				__m128 const second_surface_in_first = _mm_add_ps(candidate.found.point,
					_mm_mul_ps(havok_convex_pair_splat(-distance), candidate.found.normal));
				s_havok_local_contact_point local;
				local.inverse_transform(&transform, second_surface_in_first);
				candidate.local_point_b = local.value;
				s_havok_convex_closest_contact contact;
				contact.first_body = first_body;
				contact.second_body = second_body;
				contact.point = havok_convex_transform_point(&second_body->placement->transform, candidate.local_point_b);
				contact.point.m128_f32[3] = distance;
				contact.normal = candidate.normal.value;
				((c_havok_convex_contact_collector *)collector)->add_contact(&contact);
			}
		}
	}
	havok_timer_try_append("lt");
}

struct s_havok_manifold_body;
struct s_havok_manifold_refresh_input;
struct s_havok_world_contact_list;

// Updates the convex pair's contact manifold, the set of up to four saved contacts, and reports survivors.
// After offering the candidate to the manifold, it discards contacts deeper than the candidate by the depth
// margin or more. A miss clears all stored contacts.
// @retail 0x2eeb40
void c_havok_convex_pair_agent::process_contacts(s_havok_convex_query_body const *first_body, s_havok_convex_query_body const *second_body, void const *input, void *out)
{
	havok_timer_try_append("LtGsk");
	s_havok_convex_contact_candidate candidate;
	if (havok_convex_query_cached_contact(this, first_body, second_body, input, &candidate).value)
	{
		havok_contact_manifold_insert(first_body, second_body, input, &candidate,
			(c_havok_manifold_contact_owner *)contact_manager, points, &contact_count_int);
		havok_contact_manifold_refresh((s_havok_manifold_body const *)first_body,
			(s_havok_manifold_body const *)second_body, (s_havok_manifold_refresh_input const *)input,
			candidate.found.distance - k_contact_depth_margin, points,
			&contact_count_int, (s_havok_world_contact_list **)out, (c_havok_manifold_contact_owner *)contact_manager);
	}
	else
	{
		havok_contact_manifold_clear(points, &contact_count_int,
			(c_havok_single_contact_owner *)contact_manager);
	}
	havok_timer_try_append("lt");
}
