// @flags /O2 /GL-
// Havok (third-party physics library): the contact between a sphere and a
// box, bracketed by two marks in the timing stream: the sphere's centre is
// carried into the box's frame; outside the box, the contact is along the
// line from the nearest point of the box, when it is within the tolerance;
// inside, it is along the axis whose face is nearest. The contact keeps an
// id the owner hands out once; a miss hands the id back.
#include "havok_timer_marks.h"
#include "havok_growable_array.h"
#include "havok_agent_queries.h"
#include "sphere_box_contact.h"

// a contact: where the two sides touch, and its id
struct s_havok_sphere_box_kept_contact
{
	s_havok_sphere_box_contact where;
	unsigned short id;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_sphere_box_kept_contacts, s_havok_sphere_box_kept_contact);

struct s_havok_sphere_box_results
{
	s_havok_sphere_box_kept_contacts *contacts;
};

class c_havok_sphere_box_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *a, void const *b, void const *input, s_havok_sphere_box_kept_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// the contact of a sphere with a box, added to the output with the id the
// owner hands out; a miss drops it and hands the id back
// @retail 0x2f1b80
void c_havok_sphere_box_update::havok_sphere_box_agent_update(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("TtSphereBox");
	s_havok_sphere_box_results *results = (s_havok_sphere_box_results *)collector;
	s_havok_sphere_box_kept_contact *contact = &results->contacts->next_slot();
	if (havok_sphere_box_compute_contact(a, b, input, contact->where))
	{
		if (id == 0xffff)
		{
			id = owner->add_contact(a, b, input, contact);
		}
		unsigned short held = id;
		if (held != 0xffff)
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
		if (held != 0xffff)
		{
			owner->release_id(held);
			id = 0xffff;
		}
	}
	havok_timer_try_append("Et");
}
