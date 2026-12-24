// @flags /O2 /GL-
// Havok (third-party physics library): handing back each of 8 ids that is
// held, then deleting itself.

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
	unsigned short ids[8];

	void havok_multisphere_triangle_agent_cleanup();
};

// Hands back each of the eight contact ids the agent holds and deletes the agent.
// @retail 0x2f7ae0
void c_havok_multisphere_cleanup_view::havok_multisphere_triangle_agent_cleanup()
{
	for (int i = 0; i < 8; i++)
	{
		unsigned short id = ids[i];
		if (id != 0xffff)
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
