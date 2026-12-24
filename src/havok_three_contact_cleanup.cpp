// @flags /O2 /GL-
// Havok (third-party physics library): handing back each of 3 ids that is
// held, then deleting itself.

#include "havok_capsule_triangle.h"

class c_havok_three_contact_owner
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void release_id(unsigned short id) = 0;
};

class c_havok_three_contact_view
{
public:
	virtual ~c_havok_three_contact_view() {}

	long field_4;
	c_havok_three_contact_owner *owner;
	unsigned short ids[3];

	void havok_three_contact_agent_cleanup();
};

// Hands back each of the three contact ids the agent holds and deletes the agent.
// @retail 0x2f2870
void c_havok_three_contact_view::havok_three_contact_agent_cleanup()
{
	for (int i = 0; i < 3; i++)
	{
		unsigned short id = ids[i];
		if (id != 0xffff)
		{
			owner->release_id(id);
		}
	}
	delete this;
}

void c_havok_capsule_triangle_agent::cleanup()
{
	((c_havok_three_contact_view *)this)->havok_three_contact_agent_cleanup();
}
