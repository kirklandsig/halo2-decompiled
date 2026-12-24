// Havok (third-party physics library): the base of the agents that keep a single contact between two shapes,
// such as a sphere and a capsule. The agent's owner hands out an id for the contact and takes it back when
// the agent is cleaned up.
#ifndef SINGLE_CONTACT_PAIR_H
#define SINGLE_CONTACT_PAIR_H
#include "shape_pair_queries.h"

struct s_havok_sphere_capsule_kept_contact;

// The agent asks the owner for an id when it adds a contact and returns it when the contact ends.
class c_havok_single_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *a, void const *b, void const *input, s_havok_sphere_capsule_kept_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// All these agents store the owner at +8 and the contact id at +0xc. An id of 0xffff means no contact.
class c_havok_single_contact_view
{
public:
	virtual void slot0(int flags) = 0;
	long field_4;
	c_havok_single_contact_owner *owner;
	unsigned short id;
	void havok_single_contact_agent_cleanup();
};

class __declspec(novtable) c_single_contact_pair : public c_shape_pair_queries
{
public:
	explicit c_single_contact_pair(long value) : c_shape_pair_queries(value) {}
	virtual void cleanup() { ((c_havok_single_contact_view *)this)->havok_single_contact_agent_cleanup(); }
};
#endif
