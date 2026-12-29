// @flags /O2 /GL-
// The multisphere-triangle agent returns its contact IDs to the contact manager before deleting itself.
// It checks every sphere slot and skips those with no contact.

#include "physlib_shape_type_names.h"
#include "physlib_multisphere_triangle.h"

// The start of a contact manager's virtual table. The cleanup calls only release_id.
class c_physlib_multisphere_cleanup_owner
{
public:
	virtual void destroy(unsigned int flags) = 0;
	virtual unsigned short add_contact(void const *multisphere_body, void const *triangle_body, void const *input,
		void *contact) = 0;
	virtual void release_id(unsigned short id) = 0;
};

// This view of c_physlib_multisphere_triangle_agent gives the cleanup a typed contact manager.
class c_physlib_multisphere_cleanup_view
{
public:
	virtual ~c_physlib_multisphere_cleanup_view() {}

	unsigned short size_and_flags;
	unsigned short reference_count;
	c_physlib_multisphere_cleanup_owner *owner;
	float terms[k_physlib_triangle_term_count];
	unsigned short contact_ids[k_physlib_multisphere_capacity]; // Contact IDs, one for each sphere.

	void physlib_multisphere_triangle_agent_cleanup();
};
CHECK_LAYOUT(offsetof(c_physlib_multisphere_cleanup_view, terms) ==
	offsetof(c_physlib_multisphere_triangle_agent, terms));
CHECK_LAYOUT(offsetof(c_physlib_multisphere_cleanup_view, contact_ids) == offsetof(c_physlib_multisphere_triangle_agent, contact_ids));

// Releases every contact ID the multisphere still holds against the triangle and deletes the agent.
// @retail 0x2f7ae0
void c_physlib_multisphere_cleanup_view::physlib_multisphere_triangle_agent_cleanup()
{
	for (int i = 0; i < k_physlib_multisphere_capacity; i++)
	{
		unsigned short id = contact_ids[i];
		if (id != k_physlib_contact_id_none)
		{
			owner->release_id(id);
		}
	}
	delete this;
}

void c_physlib_multisphere_triangle_agent::cleanup()
{
	((c_physlib_multisphere_cleanup_view *)this)->physlib_multisphere_triangle_agent_cleanup();
}
