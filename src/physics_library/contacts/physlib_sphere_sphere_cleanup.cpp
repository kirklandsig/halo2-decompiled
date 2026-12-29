// @flags /O2 /GL-
// Before freeing itself, the sphere pair agent returns its contact ID to the pair's contact manager,
// which assigns the IDs.
// An ID of 0xffff means the agent holds no contact.

#include "physlib_shape_type_names.h"
#include "sphere_pair_agent.h"

// Gives back the contact ID and deletes the agent.
// @retail 0x2ef940
void c_physlib_sphere_pair_agent::cleanup()
{
	unsigned short held = unsigned_contact_id;
	if (held != k_physlib_contact_id_none)
	{
		owner->release_id(held);
		unsigned_contact_id = k_physlib_contact_id_none;
	}
	destroy(k_destroy_free_memory_flag);
}
