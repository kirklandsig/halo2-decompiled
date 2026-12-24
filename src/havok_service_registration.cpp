// @flags /O2 /GL- /GX
#include "growable_array_2d91d0.h"
#include "sized_reference_a9ef0.h"
bool __cdecl havok_object_is_cache_resident(long value);
#include "physics_allocator.h"

// Pointer array used by the library singleton registration passes.
struct lane_a_registration
{
	c_sized_reference_base *(__cdecl *create)();
	lane_a_registration *next;
	c_sized_reference_base **storage;
};
struct lane_a_registration_array
{
	lane_a_registration **data;
	long size;
	long capacity_and_flags;
	lane_a_registration_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~lane_a_registration_array();
	void append(lane_a_registration *entry)
	{
		if (size == (capacity_and_flags & 0x7fffffff))
			havok_array_double_capacity(this, sizeof(*data));
		data[size++] = entry;
	}
};

// @retail 0x2d7540
lane_a_registration_array::~lane_a_registration_array()
{
	if ((capacity_and_flags & 0x80000000) == 0)
	{
		havok_allocator()->release(data,
			(capacity_and_flags & 0x7fffffff) * 4, 0x12);
	}
}

lane_a_registration *g_480174;

// Create services whose dependencies are ready, postponing failed factories
// until a later pass. Successful retries rejoin the registration list.
// @retail 0x2d7ca0
void __cdecl havok_registered_services_create()
{
	lane_a_registration **link = &g_480174;
	lane_a_registration *entry = *link;
	lane_a_registration_array pending;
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
				lane_a_registration *next = entry->next;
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
	lane_a_registration_array entries;
	havok_array_set_capacity(&entries, 16, sizeof(*entries.data));
	for (lane_a_registration *entry = g_480174; entry; entry = entry->next)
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
// The physics' shared objects are made from the list at g_480174, which only retail's start-up fills; without it none
// of them would exist. Each record holds its create function, the next record and the global the object is stored in,
// and is linked in the order of retail's initialisers 0x378ad0, 0x378af0, 0x378b10, 0x378ba0 and 0x378c00.
class c_reference_name_registry;
class c_havok_startup_hook;
class c_havok_timing_buffer_owner;
class c_havok_processor_clock;
class c_havok_array_service;
class c_havok_startup_service;
c_reference_name_registry *__cdecl havok_object_name_registry_create();
c_havok_startup_hook *__cdecl havok_startup_hook_create();
c_havok_timing_buffer_owner *__cdecl havok_timing_buffer_owner_create();
c_havok_processor_clock *__cdecl havok_processor_clock_create();
c_havok_array_service *__cdecl havok_array_service_make();
extern c_reference_name_registry *g_48011c;
extern c_havok_startup_service *g_480148;

// The created objects' homes that nothing else in the source names yet (verified at 0x480160, 0x4801d4 and 0x4802a4:
// zero in retail's image; no instruction names them, so they are written only through these records).
c_havok_timing_buffer_owner *g_480160;
c_havok_processor_clock *g_4801d4;
c_havok_array_service *g_4802a4;

typedef c_sized_reference_base *(__cdecl *lane_a_create)();

// verified at 0x461de4: 0x2d73a0, 0, 0x48011c
lane_a_registration g_461de4 = { (lane_a_create)havok_object_name_registry_create, 0, (c_sized_reference_base **)&g_48011c };
// verified at 0x461df8: 0x2d7f40, 0, 0x480148
lane_a_registration g_461df8 = { (lane_a_create)havok_startup_hook_create, 0, (c_sized_reference_base **)&g_480148 };
// verified at 0x461e04: 0x2d8990, 0, 0x480160
lane_a_registration g_461e04 = { (lane_a_create)havok_timing_buffer_owner_create, 0, (c_sized_reference_base **)&g_480160 };
// verified at 0x461e7c: 0x2da2a0, 0, 0x4801d4
lane_a_registration g_461e7c = { (lane_a_create)havok_processor_clock_create, 0, (c_sized_reference_base **)&g_4801d4 };
// verified at 0x461ee0: 0x2dc150, 0, 0x4802a4
lane_a_registration g_461ee0 = { (lane_a_create)havok_array_service_make, 0, (c_sized_reference_base **)&g_4802a4 };

// Links one record at startup, as retail's initialisers do; the records themselves stay plain data.
struct lane_a_registration_link
{
	lane_a_registration_link(lane_a_registration *entry)
	{
		entry->next = g_480174;
		g_480174 = entry;
	}
};
static lane_a_registration_link g_461de4_link(&g_461de4);
static lane_a_registration_link g_461df8_link(&g_461df8);
static lane_a_registration_link g_461e04_link(&g_461e04);
static lane_a_registration_link g_461e7c_link(&g_461e7c);
static lane_a_registration_link g_461ee0_link(&g_461ee0);

// The solver workspace's record (verified at 0x466dd8: 0x3724b0, 0, 0x484b38). Retail's initialiser 0x379630 links it
// after the five above, so it is defined and linked after them.
struct s_havok_solver_scratch_buffer;
c_sized_reference_base *__cdecl havok_solver_workspace_create();
extern s_havok_solver_scratch_buffer *g_484b38;
lane_a_registration g_466dd8 = { havok_solver_workspace_create, 0, (c_sized_reference_base **)&g_484b38 };
static lane_a_registration_link g_466dd8_link(&g_466dd8);

// verified at 0x466de4: 0x3726f0, 0, 0x484b40, linked by 0x379650. No instruction names 0x484b40: the block is made at
// startup and given back at the end, only through this record.
class c_havok_pointer_array_service;
c_havok_pointer_array_service *__cdecl havok_pointer_array_service_create();
c_havok_pointer_array_service *g_484b40;
lane_a_registration g_466de4 = { (lane_a_create)havok_pointer_array_service_create, 0, (c_sized_reference_base **)&g_484b40 };
static lane_a_registration_link g_466de4_link(&g_466de4);

class c_havok_text_record_service;
c_havok_text_record_service *__cdecl havok_text_record_service_create();
c_havok_text_record_service *g_484b44;
lane_a_registration g_466df0 = { (lane_a_create)havok_text_record_service_create, 0, (c_sized_reference_base **)&g_484b44 };
static lane_a_registration_link g_466df0_link(&g_466df0);
#endif
