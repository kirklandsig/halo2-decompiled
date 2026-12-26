// @flags /O2 /GL-
// The sphere pair agent returns its contact ID to the owner before freeing itself.
// An ID of 0xffff means the agent holds no contact.

#include "havok_shape_type_names.h"
#include "sphere_pair_agent.h"

// Gives back the contact ID and deletes the agent.
// @retail 0x2ef940
void c_havok_sphere_pair_agent::cleanup()
{
	unsigned short held = index_word;
	if (held != k_havok_contact_id_none)
	{
		owner->release_id(held);
		index_word = k_havok_contact_id_none;
	}
	destroy(k_destroy_free_memory_flag);
}
