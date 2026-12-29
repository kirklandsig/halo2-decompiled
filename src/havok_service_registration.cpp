// @flags /O2 /GL- /GX
// The physics library's shared services, such as its clock and its working memory. Each has a record with the function
// that makes it and the global that holds it. havok_registered_services_create makes them when the library starts and
// havok_registered_services_release gives them back when it ends. The records themselves stand in
// havok_service_records.h, included at the end.

#include "havok_growable_array.h"
#include "havok_sized_reference.h"
#include "physics_allocator.h"

bool __cdecl havok_object_is_cache_resident(long value);

// The record of one service. All records hang in a list that begins at g_havok_service_registrations.
struct s_havok_registration
{
	c_sized_reference_base *(__cdecl *create)(); // Returns null while another service that it needs is missing.
	s_havok_registration *next;
	c_sized_reference_base **storage; // The global that holds the service, null as long as there is none.
};

// The records that a pass over the list has set aside. The top bit of capacity_and_flags says that the array does not
// own its memory.
struct s_havok_registration_array
{
	s_havok_registration **data;
	long size;
	long capacity_and_flags;

	s_havok_registration_array() : data(0), size(0), capacity_and_flags(k_havok_growable_unowned_flag) {}
	~s_havok_registration_array();

	void append(s_havok_registration *entry)
	{
		if (size == (capacity_and_flags & k_havok_growable_capacity_mask))
			havok_array_double_capacity(this, sizeof(*data));
		data[size++] = entry;
	}
};

// Gives the memory back if the array owns it.
// @retail 0x2d7540
s_havok_registration_array::~s_havok_registration_array()
{
	if ((capacity_and_flags & k_havok_growable_unowned_flag) == 0)
	{
		havok_allocator()->release(data,
			(capacity_and_flags & k_havok_growable_capacity_mask) * (long)sizeof(*data), k_havok_growable_array_tag);
	}
}

s_havok_registration *g_havok_service_registrations;

// Makes the services in the order of the list and leaves out those that are there already. One whose function returns
// null, because another service that it needs is missing, is tried again after the others, until all are there. It then
// stands at the end of the list.
// @retail 0x2d7ca0
void __cdecl havok_registered_services_create()
{
	s_havok_registration **link = &g_havok_service_registrations;
	s_havok_registration *entry = *link;
	s_havok_registration_array pending;
	while (entry)
	{
		if (!*entry->storage)
		{
			c_sized_reference_base *object = entry->create();
			if (object)
			{
				*entry->storage = object;
			}
			else
			{
				pending.append(entry);
				s_havok_registration *next = entry->next;
				(*link)->next = 0;
				*link = next;
				entry = next;
				continue;
			}
		}
		link = &entry->next;
		entry = *link;
	}
	while (pending.size)
	{
		for (long i = pending.size - 1; i >= 0; --i)
		{
			entry = pending.data[i];
			c_sized_reference_base *object = entry->create();
			if (object)
			{
				*entry->storage = object;
				*link = entry;
				link = &entry->next;
				--pending.size;
				pending.data[i] = pending.data[pending.size];
			}
		}
	}
}

// Releases the services from the last to the first and clears the globals that held them. All services must be there. One
// that nobody else holds is deleted, unless it lies in the tag memory of the loaded map, where it keeps its last
// reference (havok_object_is_cache_resident).
// @retail 0x2d7dd0
void __cdecl havok_registered_services_release()
{
	s_havok_registration_array entries;
	havok_array_set_capacity(&entries, 16, sizeof(*entries.data)); // room for more than the eight records
	for (s_havok_registration *entry = g_havok_service_registrations; entry; entry = entry->next)
		entries.append(entry);
	for (long i = entries.size - 1; i >= 0; --i)
	{
		c_sized_reference_base *object = *entries.data[i]->storage;
		object->reference_count--;
		if (!object->reference_count)
		{
			if (havok_object_is_cache_resident((long)object))
				object->reference_count = 1;
			else
				delete object;
		}
		*entries.data[i]->storage = 0;
	}
}

#include "havok_service_records.h"
