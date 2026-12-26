/* Havok tests two spheres for overlap, finds the closest point on the second sphere
   and keeps a contact halfway between the surfaces while the gap stays below tolerance. */

#ifndef SPHERE_PAIR_AGENT_H
#define SPHERE_PAIR_AGENT_H

#include <xmmintrin.h>
#include "pair_agent_base.h"
#include "layout_checks.h"
#include "havok_query_transform.h"

struct s_havok_sphere_contact_shape
{
	char unknown0[0xc];
	float radius;
};

struct s_havok_sphere_contact_motion
{
	char unknown0[0x50];
	__m128 position;
};

struct s_havok_sphere_contact_body
{
	s_havok_sphere_contact_shape const *shape;
	long key;
	s_havok_sphere_contact_motion const *motion;
};

class c_havok_sphere_overlap_collector;
class c_havok_sphere_contact_collector;
struct s_havok_sphere_kept_contact;
struct s_havok_sphere_update_results;

/* The owner assigns and releases contact IDs. Returning 0xffff refuses a new contact. */
class c_havok_sphere_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(s_havok_sphere_contact_body const *first_body,
		s_havok_sphere_contact_body const *second_body, s_havok_contact_query_input const *input,
		s_havok_sphere_kept_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

/* Holds the owner of the agent's contact. The constructor takes its address as a number. */
class __declspec(novtable) c_havok_sphere_agent_base : public c_havok_pair_cast_agent
{
public:
	c_havok_sphere_agent_base(long contact_manager) : value(contact_manager) {}
	union
	{
		long value;
		c_havok_sphere_contact_owner *owner;
	};
};

/* An ID of 0xffff (index -1) means it holds no contact. */
class c_havok_sphere_pair_agent : public c_havok_sphere_agent_base
{
public:
	HAVOK_REFERENCED_NEW(block_category)

	union /* one field, read as two types to match the original's code */
	{
		short index;
		unsigned short index_word;
	};

	c_havok_sphere_pair_agent(long contact_manager) : c_havok_sphere_agent_base(contact_manager), index(-1) {}

	/* Report overlapping spheres only. This test ignores tolerance. */
	virtual void get_penetrations(s_havok_sphere_contact_body const *first_body,
		s_havok_sphere_contact_body const *second_body, void const *input,
		c_havok_sphere_overlap_collector *collector);

	/* Report a point on the second sphere only when the gap is below tolerance. Its fourth component
	   holds the signed gap. The normal points toward the first centre, or along positive X at coincidence. */
	virtual void get_closest_points(s_havok_sphere_contact_body const *first_body,
		s_havok_sphere_contact_body const *second_body, s_havok_contact_query_input const *input,
		c_havok_sphere_contact_collector *collector);

	/* Sweep the first sphere. The hit collector receives the fraction of the sweep.
	   The optional start collector receives the signed gap if it starts below tolerance. */
	virtual void cast_pair(void const *first_body, void const *second_body, void const *input, void *collector,
		void *start_collector)
	{
		havok_pair_agent_linear_cast(first_body, second_body, input, collector, start_collector);
	}

	/* Discard a new contact if the owner refuses an ID. Release the ID when the gap reaches tolerance. */
	virtual void process_contacts(s_havok_sphere_contact_body const *first_body,
		s_havok_sphere_contact_body const *second_body, s_havok_contact_query_input const *input,
		s_havok_sphere_update_results *results);

	/* Return any held ID and free the agent. */
	virtual void cleanup();
	virtual void is_swapped(bool *result) { *result = false; }
	virtual void update_filter(void const *first_body, void const *second_body, void const *input)
	{
		callback_ignore_three_arguments(first_body, second_body, input);
	}

	enum { k_destroy_free_memory_flag = 1 };

	/* Destroy the agent and optionally free its memory. */
	void destroy(int flags)
	{
		if (flags & k_destroy_free_memory_flag)
			delete this;
		else
			this->~c_havok_sphere_pair_agent();
	}
};

CHECK_SIZE(c_havok_sphere_pair_agent, 0x10);
#endif
