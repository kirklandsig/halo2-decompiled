// @flags /O2 /GL-
// When the wrapped collection comes first, the welder updates contacts with the sphere first
// and restores the normals to the caller's orientation.
#include "havok_agent_queries.h"

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// Updates contacts with the sphere first, then reverses the new normals for the caller.
// Earlier entries belong to other updates and keep their original orientation.
// @retail 0x2fb910
void c_havok_sphere_contact_welder::havok_reversed_sphere_welder_update(
	void const *wrapper_body, void const *sphere_body, void const *input, s_havok_collision_output *collision_output)
{
	int i = collision_output->points->count;
	havok_sphere_welder_update_contacts(sphere_body, wrapper_body, input, collision_output);
	for (; i < collision_output->points->count; i++)
	{
		__m128 *normal = &collision_output->points->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
