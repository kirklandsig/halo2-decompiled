// @flags /O2 /GL- /GX
// Havok (third-party physics library): filling the world's table of contact factories, which chooses by the
// collision response types of two bodies what their contacts do.
#include "havok_contact_factories.h"
#include "havok_null_contacts.h"
#include "havok_reference.h"

enum
{
	_contact_response_constraint = 1,
	_contact_response_report_only = 2,
	_contact_response_ignore = 3,
	k_contact_response_type_count = 8,
	k_deleting_destructor_free_flag = 1
};

class c_havok_releasable_contact_factory
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// One factory for each pair of collision response types.
class c_havok_contact_factory_table
{
public:
	char dispatcher_base[0xc];
	c_havok_referenced_object *entry[k_contact_response_type_count][k_contact_response_type_count];

	void set_contact_factory_for_response_type(c_havok_referenced_object *factory, long response_type);
};

typedef c_havok_null_contact_factory c_havok_null_response_factory;

// Drops a reference and deletes the object with the last one. An object that came with the cache file is
// never deleted: its count goes back to 1.
inline void havok_contact_factory_release(c_havok_referenced_object *object)
{
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			// The deleting destructor is called directly, because `delete` would add a test for null.
			((c_havok_releasable_contact_factory *)object)->destroy(k_deleting_destructor_free_flag);
		}
	}
}

class c_havok_pair_factory_setup
{
public:
	char unknown0[0xc8];
	c_havok_contact_factory_table *table;

	void havok_world_register_contact_factories();
};

// Type 1 pushes bodies apart, type 2 only reports contacts, and type 3 ignores them.
// Each factory fills its row and column, so the last type registered for a pair wins.
// The table keeps its own references to the factories.
// @retail 0x30c770
void c_havok_pair_factory_setup::havok_world_register_contact_factories()
{
	c_havok_referenced_object *constraint_factory = (c_havok_referenced_object *)new c_havok_contact_constraint_factory(this);
	c_havok_referenced_object *simple_factory = (c_havok_referenced_object *)new c_havok_simple_contact_factory(this);
	c_havok_null_response_factory *null_factory = new c_havok_null_response_factory;
	c_havok_contact_factory_table *factory_table = table;
	factory_table->set_contact_factory_for_response_type(constraint_factory, _contact_response_constraint);
	factory_table->set_contact_factory_for_response_type(simple_factory, _contact_response_report_only);
	factory_table->set_contact_factory_for_response_type(null_factory, _contact_response_ignore);
	havok_contact_factory_release(constraint_factory);
	havok_contact_factory_release(simple_factory);
	havok_contact_factory_release(null_factory);
}
