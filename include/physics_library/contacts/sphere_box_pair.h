/* The two agents with which the physics library tests a sphere and a box, one for each order of the shapes. An agent
   belongs to one pair. It keeps the ID of the pair's one contact until the shapes separate beyond the
   contact range.
   The sphere-first agent casts itself to other classes to do its work: c_physlib_sphere_box_overlap below,
   and c_physlib_sphere_box_closest_view and c_physlib_sphere_box_update in physlib_agent_queries.h. */

#ifndef SPHERE_BOX_PAIR_H
#define SPHERE_BOX_PAIR_H

#include "single_contact_pair.h"
#include "physlib_agent_queries.h"

struct s_physlib_sphere_box_body;
class c_physlib_sphere_box_overlap_collector;

/* The overlap queries of the two agents below, which cast themselves to this class to call them.
   Both report the bodies in the order the caller supplied. */
class c_physlib_sphere_box_overlap
{
public:
	void physlib_sphere_box_agent_penetrations(s_physlib_sphere_box_body const *sphere_body,
		s_physlib_sphere_box_body const *box_body, void const *input,
		c_physlib_sphere_box_overlap_collector *collector);
	void physlib_box_sphere_agent_penetrations(s_physlib_sphere_box_body const *box_body,
		s_physlib_sphere_box_body const *sphere_body, void const *input, long collector_address);
};

/* The sphere comes first. The normal points out of the box. */
class c_physlib_sphere_box_agent : public c_single_contact_pair
{
public:
	short contact_id; // The owner (the contact manager) assigns it. -1 means no contact.

	explicit c_physlib_sphere_box_agent(long contact_manager) : c_single_contact_pair(contact_manager), contact_id(-1) {}

	/* Report strict overlap only. Touching alone does not count. */
	virtual void get_penetrations(void const *sphere_body, void const *box_body, void const *input, void *collector)
	{
		((c_physlib_sphere_box_overlap *)this)->physlib_sphere_box_agent_penetrations(
			(s_physlib_sphere_box_body const *)sphere_body, (s_physlib_sphere_box_body const *)box_body, input,
			(c_physlib_sphere_box_overlap_collector *)collector);
	}

	/* Report the point on the box for gaps up to and including the tolerance.
	   A sphere center inside or on the box bypasses the tolerance test. */
	virtual void get_closest_points(void const *sphere_body, void const *box_body, void const *input,
		void *collector)
	{
		((c_physlib_sphere_box_closest_view *)this)->physlib_sphere_box_agent_closest(sphere_body, box_body, input,
			collector);
	}

	/* Keeps the contact if the owner accepts it. Releases its ID on a miss. */
	virtual void process_contacts(void const *sphere_body, void const *box_body, void const *input,
		s_physlib_collision_output *collector)
	{
		((c_physlib_sphere_box_update *)this)->physlib_sphere_box_agent_update(
			sphere_body, box_body, input, collector);
	}

protected:
	/* Call the sphere-first closest-point and contact-update methods directly. The reversed pair uses these to avoid
	   dispatching back to itself. */
	void physlib_sphere_box_agent_closest(void const *sphere_body, void const *box_body, void const *input,
		void *collector)
	{
		c_physlib_sphere_box_agent::get_closest_points(sphere_body, box_body, input, collector);
	}
	void physlib_sphere_box_agent_update(void const *sphere_body, void const *box_body, void const *input,
		s_physlib_collision_output *collector)
	{
		c_physlib_sphere_box_agent::process_contacts(sphere_body, box_body, input, collector);
	}
};

/* Run the sphere query in reverse and restore the caller's body order for collectors.
   The closest-point collector moves the point onto the sphere and reverses the normal.
   Contact updates leave the point on the box and reverse only the newly added normals. */
class c_physlib_box_sphere_agent : public c_physlib_sphere_box_agent
{
public:
	explicit c_physlib_box_sphere_agent(long contact_manager) : c_physlib_sphere_box_agent(contact_manager) {}

	/* Report strict overlap only. Touching alone does not count. */
	virtual void get_penetrations(void const *box_body, void const *sphere_body, void const *input, void *collector)
	{
		((c_physlib_sphere_box_overlap *)this)->physlib_box_sphere_agent_penetrations(
			(s_physlib_sphere_box_body const *)box_body, (s_physlib_sphere_box_body const *)sphere_body, input,
			(long)collector);
	}

	virtual void get_closest_points(void const *box_body, void const *sphere_body, void const *input,
		void *collector);

	virtual void process_contacts(void const *box_body, void const *sphere_body, void const *input,
		s_physlib_collision_output *collector);
};

#endif
