// @flags /O2 /GL-
// When the transform shape comes second, the physics library collects contacts with the child
// first. Only contacts added by this call need their normals reversed.
#include <xmmintrin.h>
#include "physlib_agent_queries.h"
#include "physlib_collection_queries.h"

// Flipping each sign bit reverses the normal without changing its length.
static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4] = {
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask
};

// The fourth position component holds the signed separation between the shapes.
struct s_physlib_transform_contact
{
	__m128 position_and_distance;
	__m128 normal;
	__m128 id_and_padding;
};

// The first field of s_physlib_collision_output in physlib_collision_output.h points to the shared contact list.
// The hits argument below gives the address of that field.
struct s_physlib_transform_contact_array
{
	s_physlib_transform_contact *data;
	long size;
};

// @retail 0x2ed460
void c_physlib_transform_agent_view::physlib_transform_agent_collect_contacts_swapped(
	long other, s_physlib_transform_query_side const *transform_body, long input,
	s_physlib_transform_contact_array **hits)
{
	long i = (*hits)->size;
	physlib_transform_agent_collect_contacts(transform_body, other, input, (long)hits);
	for (; i < (*hits)->size; i++)
	{
		(*hits)->data[i].normal = _mm_xor_ps((*hits)->data[i].normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}
