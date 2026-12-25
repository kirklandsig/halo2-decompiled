// port/compat/two_forms/objects_near_a_group.cpp: the objects that a group of actors may notice,
// clump_update_prop_list.
// @part a agree: objects in a cluster
// @part b differ: objects in no cluster

#include "../../../src/ai_clumps.cpp"
#include "numbers.h"

s_record_pool *g_actors, *g_clumps, *g_object_headers;
s_structure_bsp_tag *g_loaded_level_section;
s_object_masks_storage g_object_masks_storage;

/* nothing is kept (see below), so there is nothing to sort */
extern "C" void __cdecl port_qsort(void *, size_t, size_t, int (__cdecl *)(void const *, void const *)) {}
static byte port_objects[64][0x200];
static long port_actor[sizeof(s_actor_view) / 4];
static bool port_taken[64];
static dword port_visible[16];
static int port_next;

void *actor_get_character_perception_settings(long) { return 0; }
void bitset_or(dword const *, dword const *b, dword *destination, long bit_count)
{
	for (int i = 0; i < (bit_count + 31) >> 5; i++)
		destination[i] |= b[i];
}
s_object *object_advance_walk(s_object_table_cursor *iterator)
{
	if (port_next == 64)
		return 0;
	iterator->object_index = port_next;
	return (s_object *)port_objects[port_next++];
}
/* the first call for each object the function takes up */
s_object *object_try_get(long object_index, dword)
{
	port_taken[object_index & 63] = true;
	return 0;
}

static void port_test(void)
{
	static s_record_pool actors, clumps, objects;
	static byte clump[0x50];
	static byte structure[0x200];
	static s_object_header_view headers[64];

	actors.data = (byte *)port_actor;
	clumps.data = clump;
	objects.data = (byte *)headers;
	g_actors = &actors;
	g_clumps = &clumps;
	g_object_headers = &objects;
	g_loaded_level_section = (s_structure_bsp_tag *)structure;
	*(dword **)(structure + 0x58) = port_visible;
	*(long *)(structure + 0x9c) = 512;
	for (int i = 0; i < 64; i++)
	{
		*(void **)&headers[i].object = port_objects[i];
		((s_slot_object_view *)port_objects[i])->first_child_index = NONE;
		((s_slot_object_view *)port_objects[i])->next_object_index = NONE;
	}
	for (int i = 0; i < 2000; i++)
	{
		((s_clump *)clump)->first_prop = NONE;
		((s_clump *)clump)->first_actor_index = 0;
		((s_clump *)clump)->minimum_prop_priority = 1; /* nothing is urgent enough to be kept */
		((s_actor_view *)port_actor)->next_index = NONE;
		*(short *)((byte *)port_actor + 0x254) = 0;
		for (int j = 0; j < 16; j++)
			port_visible[j] = (dword)port_step();
		for (int j = 0; j < 64; j++)
		{
			*(short *)(port_objects[j] + 0x2c) = j & 1 ? NONE : (short)(port_step() >> 23);
			port_taken[j] = false;
		}
		port_next = 0;
		port_dirty((long)port_step());
		clump_update_prop_list(0);
		for (int j = 0; j < 64; j++)
		{
			short cluster = *(short *)(port_objects[j] + 0x2c);
			/* the word in front of the console's table is 0x86868686, and bit 31 of it is set */
			long console = cluster == NONE ? 1 : (port_visible[cluster >> 5] >> (cluster & 31)) & 1;
			port_put(j & 1 ? 'b' : 'a', true, console, port_taken[j]);
		}
	}
}
