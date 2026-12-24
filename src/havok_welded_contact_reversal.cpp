// @flags /O2 /GL- /GX
// The convex welder expects the wrapped tree as the second body. When it comes first,
// the welder swaps the bodies for the contact update.
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"

// The collector can already hold other contacts. Only the new normals need reversing
// to point from the caller's second body toward the first.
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
