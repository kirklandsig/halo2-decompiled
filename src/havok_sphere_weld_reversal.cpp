// @flags /O2 /GL-
// When the wrapped collection comes first, the welder updates contacts with the sphere first
// and restores the normals to the caller's orientation.
#include "havok_agent_queries.h"

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// Only hits appended by this update need their normals reversed.
// @retail 0x2fb910
void c_havok_sphere_contact_welder::havok_reversed_sphere_welder_update(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
{
	int i = collector->hits->size;
	havok_sphere_welder_update_contacts(b, a, input, collector);
	for (; i < collector->hits->size; i++)
	{
		__m128 *normal = &collector->hits->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
