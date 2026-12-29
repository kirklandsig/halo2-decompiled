// @flags /O2 /GL- /GX
// Filling the world's table of contact factories, which chooses by the collision response types of two bodies what
// their contacts do.
#include "physlib_contact_response.h"
#include "physlib_contact_factories.h"
#include "physlib_dispatcher_views.h"
#include "physlib_null_contacts.h"
#include "physlib_reference.h"

enum
{
	k_deleting_destructor_free_flag = 1
};

class c_physlib_releasable_contact_factory
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

typedef c_physlib_null_contact_factory c_physlib_null_response_factory;

// Drops a reference and deletes the object with the last one. An object that came with the cache file is
// never deleted: its count goes back to 1.
inline void physlib_contact_factory_release(c_physlib_referenced_object *object)
{
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			// The deleting destructor is called directly, because `delete` would add a test for null.
			((c_physlib_releasable_contact_factory *)object)->destroy(k_deleting_destructor_free_flag);
		}
	}
}

// Registers contact factories for the three response types. Each factory fills its row and
// column, so the last type registered for a pair wins.
// Type 1 pushes bodies apart, type 2 only reports contacts, and type 3 ignores them.
// The table keeps its own references to the factories.
// @retail 0x30c770
void c_physlib_pair_factory_setup::physlib_world_register_contact_factories()
{
	c_physlib_referenced_object *constraint_factory = (c_physlib_referenced_object *)new c_physlib_contact_constraint_factory(this);
	c_physlib_referenced_object *simple_factory =
		(c_physlib_referenced_object *)new c_physlib_simple_contact_factory(this);
	c_physlib_null_response_factory *null_factory = new c_physlib_null_response_factory;
	c_physlib_contact_factory_table *factory_table = table;
	factory_table->set_contact_factory_for_response_type(constraint_factory, _contact_response_constraint);
	factory_table->set_contact_factory_for_response_type(simple_factory, _contact_response_report_only);
	factory_table->set_contact_factory_for_response_type(null_factory, _contact_response_ignore);
	physlib_contact_factory_release(constraint_factory);
	physlib_contact_factory_release(simple_factory);
	physlib_contact_factory_release(null_factory);
}
