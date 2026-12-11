// @flags /O2 /GL- /GX
// Havok (third-party physics library): the world's destructor. Pending work is
// flushed, every volume and body is taken out of the world, the bodies waiting
// for removal, the bodies' groups the step kept and the world's other counted
// objects are let go, the owned helpers are freed, and then the arrays.
#include "unknown_1cec30.h"
#include "world_3101c0.h"
#include "growable_array_2d91d0.h"

bool __cdecl function_279740(long value);

struct listener_world_318320;
void __cdecl function_3184d0(listener_world_318320 *world);

class class_30f030
{
public:
	void function_30f6b0();
};

class class_30d320
{
public:
	void function_30d400();
};

class c_contact_query_world
{
public:
	void *add(void *volume);
	void remove(void *volume);
};

// drops a reference; the last one deletes the object unless the game keeps it
inline void release_310a70(referenced_2d88a0 *counted)
{
	counted->reference_count--;
	if (counted->reference_count == 0)
	{
		if (function_279740((long)counted))
		{
			counted->reference_count = 1;
		}
		else
		{
			((deletable_310a70 *)counted)->destroy(1);
		}
	}
}

#include "slot_table_372a40.h"

// @retail 0x310a70
c_3101c0::~c_3101c0()
{
	if (pending.size > 0)
	{
		((class_30f030 *)this)->function_30f6b0();
	}
	locked = false;
	while (volumes.size > 0)
	{
		((c_contact_query_world *)this)->remove(volumes.data[0]);
	}
	while (active_groups.size > 0)
	{
		((hkWorld *)this)->entity_world_remove(active_groups.data[0]->m_entities[0]);
	}
	while (inactive_groups.size > 0)
	{
		((hkWorld *)this)->entity_world_remove(inactive_groups.data[0]->m_entities[0]);
	}
	if (waiting.size != 0)
	{
		for (int i = 0; i < waiting.size; i++)
		{
			release_310a70(waiting.data[i]);
		}
		waiting.size = 0;
	}
	((hkWorld *)this)->entity_world_remove(fixed_body);
	release_310a70((referenced_2d88a0 *)fixed_body);
	fixed_body = 0;
	while (fixed_group->m_entity_count > 0)
	{
		((hkWorld *)this)->entity_world_remove(fixed_group->m_entities[0]);
	}
	if (fixed_group != 0)
	{
		((deletable_310a70 *)fixed_group)->destroy(1);
	}
	fixed_group = 0;
	for (int i = 0; i < released.size; i++)
	{
		((class_30d320 *)released.data[i])->function_30d400();
		release_310a70(released.data[i]);
	}
	released.size = 0;
	function_3184d0((listener_world_318320 *)this);
	release_310a70(counted_c4);
	counted_c4 = 0;
	release_310a70(counted_c8);
	counted_c8 = 0;
	release_310a70(counted_250);
	delete helper;
	if (owned_13c != 0)
	{
		owned_13c->destroy(1);
	}
	release_310a70(counted_d0);
	void *settings_block = settings->block;
	g_memory_2d88a0->release_block(settings_block, 0x20, 0x1a);
	settings_310a70 *settings_itself = settings;
	g_memory_2d88a0->release_block(settings_itself, 0x10, 0x1a);
	if (owned_254 != 0)
	{
		owned_254->destroy(1);
	}
}
