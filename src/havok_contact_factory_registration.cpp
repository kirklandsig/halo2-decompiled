// @flags /O2 /GL- /GX
// Havok (third-party physics library): filling the world's table of contact factories, which chooses by the
// collision response types of two bodies what their contacts do.
#include "havok_contact_factories.h"
#include "havok_null_contacts.h"
#include "havok_reference.h"

class c_havok_releasable_contact_factory
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// One factory for each pair of collision response types.
class c_havok_contact_factory_table
{
public:
	char unknown0[0xc];
	c_havok_referenced_object *entry[8][8];

	void set_contact_factory_for_response_type(c_havok_referenced_object *object, long index);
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
			((c_havok_releasable_contact_factory *)object)->destroy(1);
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
	c_havok_referenced_object *first = (c_havok_referenced_object *)new c_havok_contact_constraint_factory(this);
	c_havok_referenced_object *second = (c_havok_referenced_object *)new c_havok_simple_contact_factory(this);
	c_havok_null_response_factory *third = new c_havok_null_response_factory;
	c_havok_contact_factory_table *kinds = table;
	kinds->set_contact_factory_for_response_type(first, 1);
	kinds->set_contact_factory_for_response_type(second, 2);
	kinds->set_contact_factory_for_response_type(third, 3);
	havok_contact_factory_release(first);
	havok_contact_factory_release(second);
	havok_contact_factory_release(third);
}
