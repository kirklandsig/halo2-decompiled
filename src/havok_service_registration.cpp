// @flags /O2 /GL- /GX
// The physics library's shared services, such as its clock and its working memory. Each has a record with the function
// that makes it and the global that holds it. They are made when the library starts and released when it ends.

#include "havok_growable_array.h"
#include "havok_sized_reference.h"
#include "physics_allocator.h"

bool __cdecl havok_object_is_cache_resident(long value);

struct s_havok_registration
{
	c_sized_reference_base *(__cdecl *create)(); // Returns null while another service that it needs is missing.
	s_havok_registration *next;
	c_sized_reference_base **storage; // The global that holds the service.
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

// Makes the services in the order of the list. One whose function returns nothing yet, because another service that it
// needs is missing, is tried again after the others, until all are there. It then stands at the end of the list.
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

// Releases the registered services from the last to the first and clears their pointers.
// @retail 0x2d7dd0
void __cdecl havok_registered_services_release()
{
	s_havok_registration_array entries;
	havok_array_set_capacity(&entries, 16, sizeof(*entries.data));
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

#if GAME_BUILD
// In the original, one small function for each record links it into the list before the game starts. Here the records
// and their links stand together, in the same order.
struct s_havok_registration_link
{
	s_havok_registration_link(s_havok_registration *entry)
	{
		entry->next = g_havok_service_registrations;
		g_havok_service_registrations = entry;
	}
};

typedef c_sized_reference_base *(__cdecl *havok_create_proc)();

// Writes the record of a service, with what makes it and the global that holds it, and links it into the list.
#define HAVOK_REGISTER_SERVICE(record, create, holder) \
	s_havok_registration record = { (havok_create_proc)create, 0, (c_sized_reference_base **)&holder }; \
	static s_havok_registration_link record##_link(&record)

class c_reference_name_registry;
class c_havok_startup_hook;
class c_havok_startup_service;
class c_havok_timing_buffer_owner;
class c_havok_processor_clock;
class c_havok_array_service;
class c_havok_pointer_array_service;
class c_havok_text_record_service;
struct s_havok_solver_scratch_buffer;

c_reference_name_registry *__cdecl havok_object_name_registry_create();
c_havok_startup_hook *__cdecl havok_startup_hook_create();
c_havok_timing_buffer_owner *__cdecl havok_timing_buffer_owner_create();
c_havok_processor_clock *__cdecl havok_processor_clock_create();
c_havok_array_service *__cdecl havok_array_service_make();
c_sized_reference_base *__cdecl havok_solver_workspace_create();
c_havok_pointer_array_service *__cdecl havok_pointer_array_service_create();
c_havok_text_record_service *__cdecl havok_text_record_service_create();

extern c_reference_name_registry *g_havok_object_name_registry;
extern c_havok_startup_service *g_havok_startup_service;
extern s_havok_solver_scratch_buffer *g_484b38;

// Nothing else reads these five: they hold their services from the start to the end.
c_havok_timing_buffer_owner *g_havok_timing_buffer_owner;
c_havok_processor_clock *g_havok_processor_clock;
c_havok_array_service *g_havok_array_service;
c_havok_pointer_array_service *g_havok_pointer_array_service;
c_havok_text_record_service *g_havok_text_record_service;

HAVOK_REGISTER_SERVICE(g_havok_object_name_registry_registration, havok_object_name_registry_create,
	g_havok_object_name_registry);
HAVOK_REGISTER_SERVICE(g_havok_startup_hook_registration, havok_startup_hook_create,
	g_havok_startup_service);
HAVOK_REGISTER_SERVICE(g_havok_timing_buffer_registration, havok_timing_buffer_owner_create,
	g_havok_timing_buffer_owner);
HAVOK_REGISTER_SERVICE(g_havok_processor_clock_registration, havok_processor_clock_create,
	g_havok_processor_clock);
HAVOK_REGISTER_SERVICE(g_havok_array_service_registration, havok_array_service_make,
	g_havok_array_service);

// the solver's working memory
s_havok_registration g_466dd8 = { havok_solver_workspace_create, 0, (c_sized_reference_base **)&g_484b38 };
static s_havok_registration_link g_466dd8_link(&g_466dd8);

HAVOK_REGISTER_SERVICE(g_havok_pointer_array_registration, havok_pointer_array_service_create,
	g_havok_pointer_array_service);
HAVOK_REGISTER_SERVICE(g_havok_text_record_registration, havok_text_record_service_create,
	g_havok_text_record_service);
#endif
