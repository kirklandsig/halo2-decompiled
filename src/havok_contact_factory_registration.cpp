// @flags /O2 /GL- /GX
// Havok (third-party physics library): filling the world's table of contact factories, which chooses by the
// collision response types of two bodies what their contacts do.
#include "havok_contact_factories.h"
#include "havok_null_contacts.h"

bool __cdecl havok_object_is_cache_resident(long value);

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

	void set_all(c_havok_referenced_object *object, long index);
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

// The world, as far as this file needs it.
class c_havok_pair_factory_setup
{
public:
	char unknown0[0xc8];
	c_havok_contact_factory_table *table;

	void havok_world_register_contact_factories();
};

// Response type 1 pushes the bodies apart, type 2 only reports contacts, and type 3 does nothing. Each type
// fills its whole row and column, so the later one wins: a pair gets what the higher of its two types asks
// for. The table keeps references of its own to the factories.
// @retail 0x30c770
void c_havok_pair_factory_setup::havok_world_register_contact_factories()
{
	c_havok_referenced_object *first = (c_havok_referenced_object *)new c_havok_contact_constraint_factory(this);
	c_havok_referenced_object *second = (c_havok_referenced_object *)new c_havok_simple_contact_factory(this);
	c_havok_null_response_factory *third = new c_havok_null_response_factory;
	c_havok_contact_factory_table *kinds = table;
	kinds->set_all(first, 1);
	kinds->set_all(second, 2);
	kinds->set_all(third, 3);
	havok_contact_factory_release(first);
	havok_contact_factory_release(second);
	havok_contact_factory_release(third);
}
