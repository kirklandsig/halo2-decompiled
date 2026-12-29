// @flags /O2 /GL-
// Updates the contacts of a wrapped collection and a sphere when the collection is the first body.
// The sphere welder is the agent that filters out duplicate contacts between neighboring shapes.
// Its update takes the sphere as the first body, so this function swaps the two bodies
// and restores the normals to the caller's orientation.
#include "physlib_agent_queries.h"

extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4];

// Updates the contacts with the sphere as the first body, then reverses the new normals for the caller.
// Earlier entries belong to other updates and keep their original orientation.
// @retail 0x2fb910
void c_physlib_sphere_contact_welder::physlib_reversed_sphere_welder_update(
	void const *wrapper_body, void const *sphere_body, void const *input, s_physlib_collision_output *collision_output)
{
	int i = collision_output->points->count;
	physlib_sphere_welder_update_contacts(sphere_body, wrapper_body, input, collision_output);
	for (; i < collision_output->points->count; i++)
	{
		__m128 *normal = &collision_output->points->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}
