// @flags /O2 /GL-
// The multisphere-triangle agent checks all eight sphere slots before deleting itself.
// An ID of 0xffff marks a slot with no contact to release.

#include "havok_multisphere_triangle.h"

enum
{
	k_multisphere_max_spheres = 8,
	k_havok_invalid_contact_id = 0xffff
};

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
	unsigned short ids[k_multisphere_max_spheres];

	void havok_multisphere_triangle_agent_cleanup();
};

// @retail 0x2f7ae0
void c_havok_multisphere_cleanup_view::havok_multisphere_triangle_agent_cleanup()
{
	for (int i = 0; i < k_multisphere_max_spheres; i++)
	{
		unsigned short id = ids[i];
		if (id != k_havok_invalid_contact_id)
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
