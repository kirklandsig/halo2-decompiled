// @flags /O2 /GL-
// The convex welder uses one contact's point and normal as a ray to test whether it hides
// another contact. Both contacts use the container's local coordinates.
#include "havok_weld_entry.h"
#include "havok_dot_products.h"

// This view of s_havok_collision_step_settings (havok_world_construction.cpp) has the two limits for welding.
struct s_havok_weld_limits
{
	char unknown0[0xc];
	float weld_plane_tolerance; // A distance along the ray.
	float weld_alignment_limit; // A dot product of two normals.
};

// Returns true if the contact in surface stays visible from the contact that forms the ray.
// Contacts with separation below -0.1 always stay visible. Otherwise the ray hides the contact
// when the normals' dot product is below weld_alignment_limit and the signed distance along
// the ray is at most weld_plane_tolerance. A hidden contact thus faces another way and does not
// lie in front of the ray's start by more than that distance.
// @retail 0x2f97e0
s_havok_welded_contact_answer c_havok_contact_welding_test::havok_weld_contact_is_visible(s_havok_welding_surface_ray const *ray, s_havok_weld_surface const *surface, s_havok_weld_limits const *limits)
{
	// The fourth component of the point holds the separation.
	if (surface->point.value.m128_f32[3] < -0.1f)
	{
		return true;
	}
	__m128 const direction = ray->direction;
	if (havok_vector_dot3(direction, surface->direction.value) < limits->weld_alignment_limit)
	{
		if (havok_vector_dot3(_mm_sub_ps(surface->point.value, ray->start), direction) <= limits->weld_plane_tolerance)
		{
			return false;
		}
	}
	return true;
}
