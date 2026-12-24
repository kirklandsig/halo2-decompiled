// Havok (third-party physics library): the agent that is kept for two spheres that may touch. It finds their
// overlap, their closest points and their contact.

#ifndef SPHERE_PAIR_AGENT_H
#define SPHERE_PAIR_AGENT_H
#include "pair_agent_base.h"

struct s_havok_sphere_overlap_body;
class c_havok_sphere_overlap_collector;
struct s_havok_sphere_contact_body;
struct s_havok_sphere_contact_input;
class c_havok_sphere_contact_collector;
struct s_havok_sphere_update_body;
struct s_havok_sphere_update_input;
struct s_havok_sphere_kept_contact;
struct s_havok_sphere_update_results;

// Hands out the id of a contact and takes it back. The id 0xffff stands for none.
class c_havok_sphere_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(s_havok_sphere_update_body const *a, s_havok_sphere_update_body const *b, s_havok_sphere_update_input const *input, s_havok_sphere_kept_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// Holds the owner of the agent's contact. The constructor takes its address as a number.
class __declspec(novtable) c_havok_sphere_agent_base : public c_havok_pair_cast_agent
{
public:
	c_havok_sphere_agent_base(long value_) : value(value_) {}
	union { long value; c_havok_sphere_contact_owner *owner; };
};

// The agent can keep one contact even across a gap smaller than the tolerance.
// An id of 0xffff (index -1) means it holds no contact.
class c_havok_sphere_pair_agent : public c_havok_sphere_agent_base
{
public:
	REFERENCED_NEW_2D88A0(0x1a)

	union { short index; unsigned short id; };

	c_havok_sphere_pair_agent(long value_) : c_havok_sphere_agent_base(value_), index(-1) {}
	virtual void get_penetrations(s_havok_sphere_overlap_body const *a, s_havok_sphere_overlap_body const *b, void const *input, c_havok_sphere_overlap_collector *collector);
	virtual void get_closest_points(s_havok_sphere_contact_body const *a, s_havok_sphere_contact_body const *b, s_havok_sphere_contact_input const *input, c_havok_sphere_contact_collector *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		havok_pair_agent_linear_cast(a, b, input, collector, start);
	}
	virtual void process_contacts(s_havok_sphere_update_body const *a, s_havok_sphere_update_body const *b, s_havok_sphere_update_input const *input, s_havok_sphere_update_results *out);
	virtual void cleanup();
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(void const *a, void const *b, void const *input) { callback_ignore_three_arguments(a, b, input); }

	// Destroys the agent, and also frees its memory when bit 0 of flags is set.
	void slot0(int flags)
	{
		if (flags & 1)
			delete this;
		else
			this->~c_havok_sphere_pair_agent();
	}
};

typedef char assert_sphere_pair_size[(sizeof(c_havok_sphere_pair_agent) == 0x10) ? 1 : -1];
#endif
