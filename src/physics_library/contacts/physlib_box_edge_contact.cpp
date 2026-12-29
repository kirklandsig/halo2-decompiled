// @flags /O2 /GL-
// Turns a contact between an edge of one box and an edge of another into a contact in the world.
#include "physlib_matrix_compare.h"
#include "physlib_box_contact_candidate.h"
#include "physlib_closest_hit_collector.h"

// The key of a contact between two edges, a view of s_physlib_box_manifold_entry.
struct s_physlib_edge_contact_key
{
	unsigned short first_edge_key;
	unsigned short second_edge_key;
	unsigned short id;
};

// A contact of two edges in the first box's frame, a view of s_physlib_box_contact_candidate. The builder reads the
// point on the first box's edge, the normal from the second box toward the first and the signed separation, a float
// that is copied as raw bits.
struct s_physlib_local_edge_contact
{
	__m128 first_point;
	__m128 second_point;
	__m128 normal;
	float face_sign;
	long separation;
};

// The contact in the world. The fourth component of point holds the signed separation.
struct s_physlib_world_edge_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

// Takes the point and the normal from the first box's frame into the world and copies the contact's id. The
// separation goes into the point's fourth component.
// @retail 0x305eb0
void c_physlib_edge_contact_builder::physlib_box_transform_edge_contact(s_physlib_world_edge_contact *out, s_physlib_edge_contact_key const *key, s_physlib_local_edge_contact const *feature) const
{
	out->id = key->id;
	c_query_transform const *first_transform = transform;
	__m128 const local_point = feature->first_point;
	out->point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(first_transform->axes[0], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_x)),
		_mm_mul_ps(first_transform->axes[1], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_y))),
		_mm_add_ps(_mm_mul_ps(first_transform->axes[2], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_z)), first_transform->position));

	// Reloaded to match the original's code. The normal uses the rotation alone.
	first_transform = transform;
	__m128 const local_normal = feature->normal;
	out->normal = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(first_transform->axes[0], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_x)),
		_mm_mul_ps(first_transform->axes[1], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_y))),
		_mm_mul_ps(first_transform->axes[2], _mm_shuffle_ps(local_normal, local_normal, k_physlib_splat_z)));
	((long *)&out->point)[s_physlib_closest_hit::k_physlib_hit_distance_lane] = feature->separation;
}
