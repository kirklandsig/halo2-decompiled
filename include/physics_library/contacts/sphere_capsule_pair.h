/* The two agents with which the physics library tests a sphere and a capsule, one for each order of the shapes. An
   agent belongs to one pair. It keeps the ID of the pair's one contact while the gap between the surfaces stays below
   tolerance. */

#ifndef SPHERE_CAPSULE_PAIR_H
#define SPHERE_CAPSULE_PAIR_H

#include "single_contact_pair.h"
#include "physlib_pair_collector.h"
#include "layout_checks.h"

struct s_physlib_collision_output;

/* The sphere comes first. The normal points out of the capsule. */
class c_physlib_sphere_capsule_agent : public c_single_contact_pair
{
public:
	union /* one field, read as two types to match the original's code */
	{
		short contact_id; // -1 until the owner accepts a contact.
		unsigned short unsigned_contact_id;
	};

	explicit c_physlib_sphere_capsule_agent(long contact_manager) :
		c_single_contact_pair(contact_manager), contact_id(-1) {}

	/* Report strict overlap only. Touching alone does not count. */
	virtual void get_penetrations(void const *sphere_body, void const *capsule_body, void const *input,
		void *collector)
	{
		physlib_sphere_capsule_agent_penetrations(
			(s_physlib_sphere_capsule_body const *)sphere_body,
			(s_physlib_sphere_capsule_body const *)capsule_body,
			input, (c_physlib_capsule_overlap_collector *)collector);
	}

	/* Report the point on the capsule when the gap is less than the tolerance. */
	virtual void get_closest_points(void const *sphere_body, void const *capsule_body, void const *input,
		void *collector);

	/* Adds the contact to output if the gap is below tolerance and the pair's contact manager
	   accepts it. Requests an ID only for a new contact and releases it on a miss. */
	virtual void process_contacts(void const *sphere_body, void const *capsule_body, void const *query,
		s_physlib_collision_output *output);
	void physlib_sphere_capsule_agent_penetrations(s_physlib_sphere_capsule_body const *sphere_body,
		s_physlib_sphere_capsule_body const *capsule_body, void const *input,
		c_physlib_capsule_overlap_collector *collector);

	/* Query and update the contact with the sphere first. The reversed pair calls these helpers
	   directly to avoid dispatching back to itself. */
	void physlib_sphere_capsule_query_contact(void const *sphere_body, void const *capsule_body, void const *input,
		void *collector)
	{
		c_physlib_sphere_capsule_agent::get_closest_points(sphere_body, capsule_body, input, collector);
	}
	void physlib_sphere_capsule_update_contact(void const *sphere_body, void const *capsule_body, void const *input,
		s_physlib_collision_output *collector)
	{
		c_physlib_sphere_capsule_agent::process_contacts(sphere_body, capsule_body, input, collector);
	}
};

/* Restore the caller's body order. Closest-point queries move the point to the sphere and
   reverse the normal. Contact updates keep the point on the capsule and reverse only new normals. */
class c_physlib_capsule_sphere_agent : public c_physlib_sphere_capsule_agent
{
public:
	explicit c_physlib_capsule_sphere_agent(long contact_manager) : c_physlib_sphere_capsule_agent(contact_manager) {}

	/* Report strict overlap only. Touching alone does not count. */
	virtual void get_penetrations(void const *capsule_body, void const *sphere_body, void const *input,
		void *collector)
	{
		physlib_capsule_sphere_agent_penetrations(
			(s_physlib_sphere_capsule_body const *)capsule_body,
			(s_physlib_sphere_capsule_body const *)sphere_body,
			input, (c_physlib_capsule_overlap_collector *)collector);
	}
	virtual void get_closest_points(void const *capsule_body, void const *sphere_body, void const *input,
		void *collector);
	virtual void process_contacts(void const *capsule_body, void const *sphere_body, void const *input,
		s_physlib_collision_output *collector);
	void physlib_capsule_sphere_agent_penetrations(s_physlib_sphere_capsule_body const *capsule_body,
		s_physlib_sphere_capsule_body const *sphere_body, void const *input,
		c_physlib_capsule_overlap_collector *collector);
};

CHECK_LAYOUT(offsetof(c_physlib_sphere_capsule_agent, unsigned_contact_id) ==
	offsetof(c_physlib_single_contact_view, id));
CHECK_SIZE(c_physlib_sphere_capsule_agent, 0x10);
#endif
