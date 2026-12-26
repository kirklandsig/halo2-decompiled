// @flags /O2 /GL-
// Havok (third-party physics library): turns a contact between an edge of one box and an edge of another into
// a contact in the world.
#include <xmmintrin.h>

struct s_havok_edge_contact_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_havok_edge_contact_key
{
	unsigned short index;
	unsigned short field_2;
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

// The part of a box pair's query with the first box's transform.
class c_havok_edge_contact_builder
{
public:
	char unknown0[0x14];
	s_havok_edge_contact_transform *transform;

	void havok_box_transform_edge_contact(s_havok_world_edge_contact *out, s_havok_edge_contact_key const *key, s_havok_local_edge_contact const *feature) const;
};

// Takes the point and the normal from the first box's frame into the world and copies the contact's id. The
// distance goes into the point's fourth component.
// @retail 0x305eb0
void c_havok_edge_contact_builder::havok_box_transform_edge_contact(s_havok_world_edge_contact *out, s_havok_edge_contact_key const *key, s_havok_local_edge_contact const *feature) const
{
	out->id = key->id;
	s_havok_edge_contact_transform const *first_transform = transform;
	__m128 const local_point = feature->point;
	out->point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(first_transform->axes[0], _mm_shuffle_ps(local_point, local_point, 0x00)),
		_mm_mul_ps(first_transform->axes[1], _mm_shuffle_ps(local_point, local_point, 0x55))),
		_mm_add_ps(_mm_mul_ps(first_transform->axes[2], _mm_shuffle_ps(local_point, local_point, 0xaa)), first_transform->position));

	// Reloaded to match the original's code. The normal uses the rotation alone.
	first_transform = transform;
	__m128 const local_normal = feature->normal;
	out->normal = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(first_transform->axes[0], _mm_shuffle_ps(local_normal, local_normal, 0x00)),
		_mm_mul_ps(first_transform->axes[1], _mm_shuffle_ps(local_normal, local_normal, 0x55))),
		_mm_mul_ps(first_transform->axes[2], _mm_shuffle_ps(local_normal, local_normal, 0xaa)));
	((long *)&out->point)[3] = feature->distance;
}
