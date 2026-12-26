// @flags /O2 /GL-
// Havok (third-party physics library): turns a contact between an edge of one box and an edge of another into
// a contact in the world.
#include "havok_matrix_compare.h"
#include "havok_box_contact_candidate.h"

struct s_havok_edge_contact_key
{
	unsigned short first_edge_key;
	unsigned short second_edge_key;
	unsigned short id;
};

// A contact of two edges in the first box's frame: the point on the first box's edge, the normal, and the
// distance, a float that is copied as raw bits.
struct s_havok_local_edge_contact
{
	__m128 point;
	char unknown10[0x10];
	__m128 normal;
	char unknown30[4];
	long distance;
};

struct s_havok_world_edge_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

// Takes the point and the normal from the first box's frame into the world and copies the contact's id. The
// distance goes into the point's fourth component.
// @retail 0x305eb0
void c_havok_edge_contact_builder::havok_box_transform_edge_contact(s_havok_world_edge_contact *out, s_havok_edge_contact_key const *key, s_havok_local_edge_contact const *feature) const
{
	out->id = key->id;
	c_query_transform const *first_transform = transform;
	__m128 const local_point = feature->point;
	out->point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(first_transform->axes[0], _mm_shuffle_ps(local_point, local_point, k_havok_splat_x)),
		_mm_mul_ps(first_transform->axes[1], _mm_shuffle_ps(local_point, local_point, k_havok_splat_y))),
		_mm_add_ps(_mm_mul_ps(first_transform->axes[2], _mm_shuffle_ps(local_point, local_point, k_havok_splat_z)), first_transform->position));

	// Reloaded to match the original's code. The normal uses the rotation alone.
	first_transform = transform;
	__m128 const local_normal = feature->normal;
	out->normal = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(first_transform->axes[0], _mm_shuffle_ps(local_normal, local_normal, k_havok_splat_x)),
		_mm_mul_ps(first_transform->axes[1], _mm_shuffle_ps(local_normal, local_normal, k_havok_splat_y))),
		_mm_mul_ps(first_transform->axes[2], _mm_shuffle_ps(local_normal, local_normal, k_havok_splat_z)));
	((long *)&out->point)[3] = feature->distance;
}
