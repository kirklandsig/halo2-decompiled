// @flags /O2 /GL-
// The triangle agent reuses the sphere set's contact update, which tracks one contact per sphere.
// With the triangle first in the pair, the normals must point from the spheres towards the triangle.
#include "physlib_multisphere_triangle.h"
#include "physlib_agent_queries.h"

extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4];

// Updates the contacts between the triangle and the spheres and reverses the new contact normals.
// The output can already hold hits from other pairs. Their normals stay unchanged.
// @retail 0x2f88a0
void c_physlib_triangle_multisphere_agent::process_contacts(void const *triangle_body, void const *multisphere_body, void const *input, s_physlib_collision_output *output)
{
	int i = output->points->count;
	physlib_multisphere_triangle_agent_update(multisphere_body, triangle_body, input, output);
	for (; i < output->points->count; i++)
	{
		__m128 *normal = &output->points->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}
