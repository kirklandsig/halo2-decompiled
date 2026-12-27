// @flags /O2 /GL-
// The agent of a sphere and a box updates their contact in every step. The contact keeps one ID as long as
// the two stay together. The timing marks cover both the contact test and changes to the owner's list of contacts.
#include "havok_shape_type_names.h"
#include "havok_timer_marks.h"
#include "havok_growable_array.h"
#include "havok_agent_queries.h"
#include "sphere_box_contact.h"

struct s_havok_sphere_box_kept_contact
{
	s_havok_sphere_box_contact where;
	unsigned short id;
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_sphere_box_kept_contacts, s_havok_sphere_box_kept_contact);

struct s_havok_sphere_box_results
{
	s_havok_sphere_box_kept_contacts *contacts;
};

// The pair's contact manager gives out the IDs and takes them back. 0xffff refuses a new contact.
class c_havok_sphere_box_contact_owner
{
public:
	virtual void destructor_slot() {}
	virtual unsigned short add_contact(void const *a, void const *b, void const *input, s_havok_sphere_box_kept_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// Adds the contact of the sphere and the box to the results, with the ID it already has or a new one from the owner.
// On a miss the agent discards the reserved output slot and releases any ID it holds. If the owner returns
// 0xffff for a new contact, the agent discards the slot too.
// @retail 0x2f1b80
void c_havok_sphere_box_update::havok_sphere_box_agent_update(
	void const *sphere_body, void const *box_body, void const *input, void *collision_output)
{
	havok_timer_try_append("TtSphereBox");
	s_havok_sphere_box_results *results = (s_havok_sphere_box_results *)collision_output;
	s_havok_sphere_box_kept_contact *contact = &results->contacts->next_slot();
	if (havok_sphere_box_compute_contact(sphere_body, box_body, input, contact->where))
	{
		if (id == k_havok_contact_id_none)
		{
			id = owner->add_contact(sphere_body, box_body, input, contact);
		}
		unsigned short held = id;
		if (held != k_havok_contact_id_none)
		{
			contact->id = held;
		}
		else
		{
			results->contacts->size--;
		}
	}
	else
	{
		results->contacts->size--;
		unsigned short held = id;
		if (held != k_havok_contact_id_none)
		{
			owner->release_id(held);
			id = k_havok_contact_id_none;
		}
	}
	havok_timer_try_append("Et");
}
