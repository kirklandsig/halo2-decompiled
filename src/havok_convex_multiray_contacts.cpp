// @flags /O2 /GL-
// Updates the contacts of a convex body paired with a multiray body, in that order. A multiray shape
// is a set of line segments. The agent swaps the two bodies so the multiray query receives the rays first.

#include "havok_agent_queries.h"

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// Collects contacts by passing the rays first and the convex shape second.
// Only new hits need their normals reversed to match the caller's order.
// @retail 0x2f94a0
void c_havok_multiray_update_view::havok_convex_multiray_agent_update(void const *convex_body, void const *multiray_body, void const *input, s_havok_collision_output *collision_output)
{
	int contact_index = collision_output->points->count;
	havok_multiray_convex_agent_update(multiray_body, convex_body, input, collision_output);
	for (; contact_index < collision_output->points->count; contact_index++)
	{
		__m128 *normal = &collision_output->points->data[contact_index].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
