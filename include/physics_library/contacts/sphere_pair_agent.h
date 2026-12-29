/* The agent that the physics library keeps for two spheres that may touch. It tests them for overlap, finds the
   closest point on the second sphere and keeps a contact halfway between the surfaces while the gap
   stays below the tolerance. physlib_sphere_sphere_agent_create makes one, process_contacts updates its
   contact in each step. */

#ifndef SPHERE_PAIR_AGENT_H
#define SPHERE_PAIR_AGENT_H

#include <xmmintrin.h>
#include "pair_agent_base.h"
#include "layout_checks.h"
#include "physlib_query_transform.h"

/* The part of the sphere shape that these tests read. */
struct s_physlib_sphere_contact_shape
{
	char model_shape[0xc]; // c_model_shape includes the user value.
	float radius;
};

/* The part of s_physlib_query_placement that these tests read. Turning a sphere changes nothing. */
struct s_physlib_sphere_contact_motion
{
	char centers_and_axes[0x50]; // the two world centers and the three rotation columns
	__m128 position;
};
CHECK_OFFSET(s_physlib_sphere_contact_motion, position, offsetof(s_physlib_query_placement, transform.position));

/* One side of the pair. */
struct s_physlib_sphere_contact_body
{
	s_physlib_sphere_contact_shape const *shape;
	long key; // Child key in the parent shape, -1 for a standalone shape.
	s_physlib_sphere_contact_motion const *motion;
};

class c_physlib_sphere_overlap_collector;
class c_physlib_sphere_contact_collector;
struct s_physlib_sphere_kept_contact;
struct s_physlib_sphere_update_results;

/* The contact manager of the pair. It assigns the IDs of contacts and takes them back. Returning
   k_physlib_contact_id_none (0xffff) refuses a new contact. Nothing here calls the first slot. */
class c_physlib_sphere_contact_owner
{
public:
	virtual void unused_destructor_slot() {}
	virtual unsigned short add_contact(s_physlib_sphere_contact_body const *first_body,
		s_physlib_sphere_contact_body const *second_body, s_physlib_contact_query_input const *input,
		s_physlib_sphere_kept_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

/* Holds the contact manager of the pair. The constructor takes its address as a number, so
   contact_manager and owner are the same value. */
class __declspec(novtable) c_physlib_sphere_agent_base : public c_physlib_pair_cast_agent
{
public:
	c_physlib_sphere_agent_base(long manager) : contact_manager(manager) {}
	union
	{
		long contact_manager;
		c_physlib_sphere_contact_owner *owner;
	};
};

/* Tests the two spheres and keeps the ID of their contact between steps. */
class c_physlib_sphere_pair_agent : public c_physlib_sphere_agent_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_pair_agent_memory_class)

	union /* one field, read as two types to match the original's code */
	{
		short contact_id; // -1 without a contact
		unsigned short unsigned_contact_id; // k_physlib_contact_id_none (0xffff) without a contact
	};

	c_physlib_sphere_pair_agent(long manager) : c_physlib_sphere_agent_base(manager), contact_id(-1) {}

	/* Report the pair to the collector if the spheres overlap. This test ignores the tolerance. */
	virtual void get_penetrations(s_physlib_sphere_contact_body const *first_body,
		s_physlib_sphere_contact_body const *second_body, void const *input,
		c_physlib_sphere_overlap_collector *collector);

	/* Report a point on the second sphere only when the gap is below tolerance. Its fourth component
	   holds the signed gap. The normal points toward the first center, or along positive X at coincidence. */
	virtual void get_closest_points(s_physlib_sphere_contact_body const *first_body,
		s_physlib_sphere_contact_body const *second_body, s_physlib_contact_query_input const *input,
		c_physlib_sphere_contact_collector *collector);

	/* Sweep the first sphere. The hit collector receives the fraction of the sweep.
	   The optional start collector receives the signed gap if it starts below tolerance. */
	virtual void cast_pair(void const *first_body, void const *second_body, void const *input, void *collector,
		void *start_collector)
	{
		physlib_pair_agent_linear_cast(first_body, second_body, input, collector, start_collector);
	}

	/* Add the contact to the results while the gap is below the tolerance and keep its ID. Discard a new
	   contact if the owner refuses an ID. Release the ID when the gap reaches the tolerance. */
	virtual void process_contacts(s_physlib_sphere_contact_body const *first_body,
		s_physlib_sphere_contact_body const *second_body, s_physlib_contact_query_input const *input,
		s_physlib_sphere_update_results *results);

	/* Release any contact ID to its owner and free the agent. */
	virtual void cleanup();
	virtual void is_swapped(bool *result) { *result = false; }
	virtual void update_filter(void const *first_body, void const *second_body, void const *input)
	{
		ignore_filter_change(first_body, second_body, input);
	}

	enum { k_destroy_free_memory_flag = 1 };

	/* Destroy the agent and optionally free its memory. */
	void destroy(int flags)
	{
		if (flags & k_destroy_free_memory_flag)
			delete this;
		else
			this->~c_physlib_sphere_pair_agent();
	}
};

CHECK_SIZE(c_physlib_sphere_pair_agent, 0x10);
#endif
