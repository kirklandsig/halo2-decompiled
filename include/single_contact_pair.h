/* Havok keeps at most one contact for these pairs of shapes, such as a sphere and a capsule.
   The agent keeps its contact ID until the shapes leave contact range or the agent is deleted. */

#ifndef SINGLE_CONTACT_PAIR_H
#define SINGLE_CONTACT_PAIR_H
#include "shape_pair_queries.h"

struct s_havok_sphere_capsule_kept_contact;

/* The contact manager assigns ids. An id of 0xffff means it refused the contact. */
class c_havok_single_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *first_body, void const *second_body,
		void const *input, s_havok_sphere_capsule_kept_contact *contact)
	{
		return 0;
	}
	virtual void release_id(unsigned short id) {}
};

/* Cleanup sees the same fields in every single-contact agent. */
class c_havok_single_contact_view
{
public:
	virtual void slot0(int flags) = 0;
	long size_and_reference_count;
	c_havok_single_contact_owner *owner;
	unsigned short id; /* 0xffff when no contact is held */

	/* Release any held id, then delete the agent through slot0. */
	void havok_single_contact_agent_cleanup();
};

/* Base for shape pairs that share this cleanup but test for contact in different ways. */
class __declspec(novtable) c_single_contact_pair : public c_shape_pair_queries
{
public:
	explicit c_single_contact_pair(long manager_address) : c_shape_pair_queries(manager_address) {}
	virtual void cleanup() { ((c_havok_single_contact_view *)this)->havok_single_contact_agent_cleanup(); }
};

#endif
