// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object kept for a pair of
// convex shapes (constructor 0x2ee2e0), and the queries that pass a pair on
// when the search between its shapes finds them touching, or pass on the
// contact it finds.
#include "havok_convex_pair.h"
#include "havok_timer_marks.h"

// Creates an agent with a search state for the two convex shapes.
// @retail 0x2ee390
void *__cdecl havok_convex_agent_create(long arg_0, long arg_1, long arg_2, long value)
{
	return new c_havok_convex_pair_agent((s_havok_transform_agent_side const *)arg_0, (s_havok_transform_agent_side const *)arg_1, value);
}

// the search run from the pair's kept state; the pair passed on when it
// fails, or when the shapes' radii cover the distance it finds
// @retail 0x2ee3f0
void c_havok_convex_pair_agent::havok_convex_cached_penetrations(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input, c_havok_convex_penetration_collector *collector)
{
	havok_timer_try_append("TtGsk");
	c_havok_pair_support_shape const *first = a->shape;
	c_havok_pair_support_shape const *second = b->shape;
	c_query_transform transform;
	transform.inverse_product(&a->placement->transform, &b->placement->transform);
	c_havok_convex_feature_search search;
	search.skips_penetration_search = true;
	s_havok_convex_search_result closest;
	int status = search.havok_convex_find_closest_features(first, second, &transform, &state, &closest);
	havok_timer_try_append("Et");
	if (status == 0)
	{
		if (closest.point.m128_f32[3] - first->radius - second->radius < 0.0f)
		{
			collector->slot_1(a, b);
		}
	}
	else
	{
		collector->slot_1(a, b);
	}
}

// the same with a search state started for the pair alone
// @retail 0x2ee500
void __cdecl havok_convex_query_penetrations(void const *a_, void const *b_, void const *input, void *collector_)
{
	s_havok_convex_query_body const *a = (s_havok_convex_query_body const *)a_;
	s_havok_convex_query_body const *b = (s_havok_convex_query_body const *)b_;
	c_havok_convex_penetration_collector *collector = (c_havok_convex_penetration_collector *)collector_;
	havok_timer_try_append("TtGsk");
	c_havok_pair_support_shape const *first = a->shape;
	c_havok_pair_support_shape const *second = b->shape;
	c_query_transform transform;
	transform.inverse_product(&a->placement->transform, &b->placement->transform);
	s_havok_convex_search_state state;
	if (second->type() == 5)
	{
		state.havok_convex_start_triangle_search(first, (s_havok_pair_search_triangle const *)second, &transform);
	}
	else
	{
		state.start(first, second, &transform);
	}
	c_havok_convex_feature_search search;
	search.skips_penetration_search = true;
	s_havok_convex_search_result closest;
	int status = search.havok_convex_find_closest_features(first, second, &transform, &state, &closest);
	havok_timer_try_append("Et");
	if (status != 0 || closest.point.m128_f32[3] - first->radius - second->radius < 0.0f)
	{
		collector->slot_1(a, b);
	}
}

// @retail 0x2ee610
s_havok_convex_contact_result c_havok_convex_pair_agent::find_contact(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input, s_havok_convex_contact_candidate *out)
{
	return havok_convex_query_cached_contact(this, a, b, input, out);
}

// the contact of two convex shapes, with a search state started for the
// pair alone: the closest points the search finds, taken onto the shapes'
// surfaces, passed on when they are within the tolerance
// @retail 0x2ee8b0
void __cdecl havok_convex_query_closest_points(void const *a_, void const *b_, void const *input, void *collector)
{
	havok_timer_try_append("LtGsk");
	s_havok_convex_query_body const *a = (s_havok_convex_query_body const *)a_;
	s_havok_convex_query_body const *b = (s_havok_convex_query_body const *)b_;
	c_havok_pair_support_shape const *first = a->shape;
	c_havok_pair_support_shape const *second = b->shape;
	s_havok_convex_contact_candidate kept;
	c_query_transform transform;
	transform.inverse_product(&a->placement->transform, &b->placement->transform);
	s_havok_convex_search_state state;
	if (second->type() == 5)
	{
		state.havok_convex_start_triangle_search(first, (s_havok_pair_search_triangle const *)second, &transform);
	}
	else
	{
		state.start(first, second, &transform);
	}
	first = a->shape;
	second = b->shape;
	c_havok_convex_feature_search search;
	search.skips_penetration_search = false;
	{
		s_havok_convex_search_result closest;
		if (search.havok_convex_find_closest_features(first, second, &transform, &state, &closest) == 0)
		{
			((c_havok_convex_contact_builder const *)&search)->havok_convex_extract_contact(&state, (s_havok_separating_plane *)&closest, &kept.found);
			kept.normal.rotate(&a->placement->transform, &kept.found.normal);
			float const distance = kept.found.distance - first->radius - second->radius;
			kept.found.distance = distance;
			if (distance < ((s_havok_convex_query_input const *)input)->tolerance)
			{
				kept.found.point = _mm_add_ps(kept.found.point, _mm_mul_ps(havok_convex_pair_splat(-first->radius), kept.found.normal));
				__m128 const surface = _mm_add_ps(kept.found.point, _mm_mul_ps(havok_convex_pair_splat(-distance), kept.found.normal));
				s_havok_local_contact_point local;
				local.inverse_transform(&transform, surface);
				kept.local_point = local.value;
				s_havok_convex_closest_contact contact;
				contact.a = a;
				contact.b = b;
				contact.point = havok_convex_transform_point(&b->placement->transform, kept.local_point);
				contact.point.m128_f32[3] = distance;
				contact.normal = kept.normal.value;
				((c_havok_convex_contact_collector *)collector)->add_contact(&contact);
			}
		}
	}
	havok_timer_try_append("lt");
}

struct s_havok_contact_candidate;
struct s_havok_manifold_body;
struct s_havok_manifold_refresh_input;
struct s_havok_manifold_contact;
struct s_havok_world_contact_list;
class c_havok_contact_id_owner;
typedef s_havok_contact_manifold_point s_3029d0_entry;
typedef c_havok_single_contact_owner class_3029d0_owner;

void __cdecl havok_contact_manifold_insert(void const *a, void const *b, void const *input, s_havok_contact_candidate const *candidate, c_havok_manifold_contact_owner *owner, s_havok_contact_manifold_point *points, int *count);
void __cdecl havok_contact_manifold_refresh(s_havok_manifold_body const *a, s_havok_manifold_body const *b, s_havok_manifold_refresh_input const *input, float minimum,
	s_havok_manifold_contact *contacts, int *count, s_havok_world_contact_list **out_list, c_havok_contact_id_owner *ids);

// @retail 0x2eeb40
void c_havok_convex_pair_agent::process_contacts(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input_, void *out)
{
	havok_timer_try_append("LtGsk");
	s_havok_convex_contact_candidate kept;
	if (havok_convex_query_cached_contact(this, a, b, input_, &kept).value)
	{
		havok_contact_manifold_insert(a, b, input_, (s_havok_contact_candidate const *)&kept, (c_havok_manifold_contact_owner *)contact_manager, points, (int *)&contact_count);
		havok_contact_manifold_refresh((s_havok_manifold_body const *)a, (s_havok_manifold_body const *)b, (s_havok_manifold_refresh_input const *)input_, kept.found.distance - 0.001f,
			(s_havok_manifold_contact *)points, (int *)&contact_count, (s_havok_world_contact_list **)out, (c_havok_contact_id_owner *)contact_manager);
	}
	else
	{
		havok_contact_manifold_clear((s_3029d0_entry *)points, (int *)&contact_count, (class_3029d0_owner *)contact_manager);
	}
	havok_timer_try_append("lt");
}
