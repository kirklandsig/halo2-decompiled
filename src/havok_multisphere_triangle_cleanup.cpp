// @flags /O2 /GL-
// The multisphere-triangle agent returns its contact IDs to the contact manager before deleting itself.
// It checks every sphere slot and skips those with no contact.

#include "havok_shape_type_names.h"
#include "havok_multisphere_triangle.h"

class c_havok_multisphere_cleanup_owner
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void release_id(unsigned short id) = 0;
};

class c_havok_multisphere_cleanup_view
{
public:
	virtual ~c_havok_multisphere_cleanup_view() {}

	long field_4;
	c_havok_multisphere_cleanup_owner *owner;
	char unknown_c[0x1c - 0xc];
	unsigned short indices[k_havok_multisphere_capacity];

	void havok_multisphere_triangle_agent_cleanup();
};

// Releases every contact ID the multisphere still holds against the triangle and deletes the agent.
// @retail 0x2f7ae0
void c_havok_multisphere_cleanup_view::havok_multisphere_triangle_agent_cleanup()
{
	for (int i = 0; i < k_havok_multisphere_capacity; i++)
	{
		unsigned short id = indices[i];
		if (id != k_havok_contact_id_none)
		{
			owner->release_id(id);
		}
	}
	delete this;
}

void c_havok_multisphere_triangle_agent::cleanup()
{
	((c_havok_multisphere_cleanup_view *)this)->havok_multisphere_triangle_agent_cleanup();
}
