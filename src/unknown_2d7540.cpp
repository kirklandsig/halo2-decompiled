// @flags /O2 /GL- /GX
#include "growable_array_2d91d0.h"
#include "sized_reference_a9ef0.h"
bool __cdecl function_279740(long value);
#include "physics_allocator.h"

// Pointer array used by the library singleton registration passes.
struct lane_a_registration
{
	c_sized_reference_a9ef0 *(__cdecl *create)();
	lane_a_registration *next;
	c_sized_reference_a9ef0 **storage;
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
			function_2d91d0(this, sizeof(*data));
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
void __cdecl initialize_registered_services_2d7ca0()
{
	lane_a_registration **link = &g_480174;
	lane_a_registration *entry = *link;
	lane_a_registration_array pending;
	while (entry)
	{
		if (!*entry->storage)
		{
			c_sized_reference_a9ef0 *object = entry->create();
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
			c_sized_reference_a9ef0 *object = entry->create();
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

// @retail 0x2d7dd0
void __cdecl function_2d7dd0()
{
	lane_a_registration_array entries;
	function_2d9160(&entries, 16, sizeof(*entries.data));
	for (lane_a_registration *entry = g_480174; entry; entry = entry->next)
		entries.append(entry);
	for (long i = entries.size - 1; i >= 0; --i)
	{
		c_sized_reference_a9ef0 *object = *entries.data[i]->storage;
		object->reference_count--;
		if (!object->reference_count)
		{
			if (function_279740((long)object))
				object->reference_count = 1;
			else
				delete object;
		}
		*entries.data[i]->storage = 0;
	}
}
#if GAME_BUILD
// The registrations retail links into g_480174 at startup, for the game build only: each record holds its create
// function, the next record (0 until linked) and the global the created object is stored in. Retail's initialisers
// 0x378ad0, 0x378af0, 0x378b10, 0x378ba0 and 0x378c00 each do `record.next = g_480174; g_480174 = &record;` in this
// order, so the records are defined (and linked) in ascending address order.
class c_reference_name_registry;
class class_2da270;
class scratch_owner_2d88a0;
class empty_2da2a0;
class array_owner_2dc150;
class bootstrap_service_2d8780;
c_reference_name_registry *__cdecl function_2d73a0();
class_2da270 *__cdecl function_2d7f40();
scratch_owner_2d88a0 *__cdecl function_2d8990();
empty_2da2a0 *__cdecl function_2da2a0();
array_owner_2dc150 *__cdecl function_2dc150();
extern c_reference_name_registry *g_48011c;
extern bootstrap_service_2d8780 *g_480148;

// The created objects' homes that nothing else in the source names yet (verified at 0x480160, 0x4801d4 and 0x4802a4:
// zero in retail's image; no instruction names them, so they are written only through these records).
scratch_owner_2d88a0 *g_480160;
empty_2da2a0 *g_4801d4;
array_owner_2dc150 *g_4802a4;

typedef c_sized_reference_a9ef0 *(__cdecl *lane_a_create)();

// verified at 0x461de4: 0x2d73a0, 0, 0x48011c
lane_a_registration g_461de4 = { (lane_a_create)function_2d73a0, 0, (c_sized_reference_a9ef0 **)&g_48011c };
// verified at 0x461df8: 0x2d7f40, 0, 0x480148
lane_a_registration g_461df8 = { (lane_a_create)function_2d7f40, 0, (c_sized_reference_a9ef0 **)&g_480148 };
// verified at 0x461e04: 0x2d8990, 0, 0x480160
lane_a_registration g_461e04 = { (lane_a_create)function_2d8990, 0, (c_sized_reference_a9ef0 **)&g_480160 };
// verified at 0x461e7c: 0x2da2a0, 0, 0x4801d4
lane_a_registration g_461e7c = { (lane_a_create)function_2da2a0, 0, (c_sized_reference_a9ef0 **)&g_4801d4 };
// verified at 0x461ee0: 0x2dc150, 0, 0x4802a4
lane_a_registration g_461ee0 = { (lane_a_create)function_2dc150, 0, (c_sized_reference_a9ef0 **)&g_4802a4 };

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
struct scratch_31c100;
c_sized_reference_a9ef0 *__cdecl function_3724b0();
extern scratch_31c100 *g_484b38;
lane_a_registration g_466dd8 = { function_3724b0, 0, (c_sized_reference_a9ef0 **)&g_484b38 };
static lane_a_registration_link g_466dd8_link(&g_466dd8);

// verified at 0x466de4: 0x3726f0, 0, 0x484b40, linked by 0x379650. No instruction names 0x484b40: the block is made at
// startup and given back at the end, only through this record.
class pointer_storage_372680;
pointer_storage_372680 *__cdecl allocate_pointer_storage_3726f0();
pointer_storage_372680 *g_484b40;
lane_a_registration g_466de4 = { (lane_a_create)allocate_pointer_storage_3726f0, 0, (c_sized_reference_a9ef0 **)&g_484b40 };
static lane_a_registration_link g_466de4_link(&g_466de4);

class record_storage_372800;
record_storage_372800 *__cdecl allocate_record_storage_372790();
record_storage_372800 *g_484b44;
lane_a_registration g_466df0 = { (lane_a_create)allocate_record_storage_372790, 0, (c_sized_reference_a9ef0 **)&g_484b44 };
static lane_a_registration_link g_466df0_link(&g_466df0);
#endif
