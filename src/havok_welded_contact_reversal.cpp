// @flags /O2 /GL- /GX
// Havok (third-party physics library): a query between the two sides of a
// pair run with the sides the other way round.
#include "pair_agents_2eab70.h"
#include "side_swap_collectors_2eb1d0.h"
#include "swapped_query_2ed2a0.h"

// with the two sides the other way round, the normals of the hits it adds
// flipped back
// @retail 0x2faa60
void c_havok_convex_contact_welder::havok_reversed_convex_welder_update(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
{
	int i = collector->hits->size;
	havok_convex_welder_update_contacts(b, a, input, collector);
	for (; i < collector->hits->size; i++)
	{
		__m128 *normal = &collector->hits->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
