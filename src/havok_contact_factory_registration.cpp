// @flags /O2 /GL- /GX
// Havok (third-party physics library): three objects made for an object and
// put, as kinds 1, 2 and 3, in every row and column of its table; the table
// keeps its own references to them.
#include "havok_contact_factories.h"
#include "havok_null_contacts.h"

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_releasable_contact_factory
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

class c_havok_contact_factory_table
{
public:
	char unknown0[0xc];
	c_havok_referenced_object *entry[8][8];

	void set_all(c_havok_referenced_object *object, long index);
};

typedef c_havok_null_contact_factory c_havok_null_response_factory;

// drops a reference, deleting the object with the last one; objects that
// came with the cache file are never deleted, their count goes back to 1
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
			// the deleting destructor, first in the vtable, without the null
			// test `delete` adds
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

// Installs the constraint, simple and null contact manager factories by collision response type.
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
