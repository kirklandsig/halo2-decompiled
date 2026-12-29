// @flags /O2 /GL- /GX
// Updates contacts when the first body wraps a tree of convex parts.
// The welder discards contacts hidden by neighboring parts. It expects the tree second,
// so this update swaps the bodies and restores the direction of the new contact normals.
#include "physlib_agent_queries.h"
#include "physlib_reversed_collectors.h"
#include "physlib_reversed_cast.h"

// Updates contacts with the bodies swapped and reverses the normals of the new contacts.
// The collision output can already hold other contacts, so their normals stay unchanged.
// The new normals point from the caller's second body toward the first.
// @retail 0x2faa60
void c_physlib_convex_contact_welder::physlib_reversed_convex_welder_update(
	void const *wrapper_body, void const *convex_body, void const *input, s_physlib_collision_output *collision_output)
{
	int i = collision_output->points->count;
	physlib_convex_welder_update_contacts(convex_body, wrapper_body, input, collision_output);
	for (; i < collision_output->points->count; i++)
	{
		__m128 *normal = &collision_output->points->data[i].normal;
		*normal = _mm_xor_ps(*normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}
