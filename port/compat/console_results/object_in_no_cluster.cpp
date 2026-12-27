// Check that updating an actor group's list of nearby objects looks up an object with no cluster
// exactly once. The group has no actors. For cluster index -1, the console reads the high bit of
// the object iterator's signature just before the cluster mask. That bit is set, so the object
// gets a lookup regardless of what was on the stack. The update is in src/ai_clumps.cpp.

#include "../../../src/ai_clumps.cpp"
#include "check.h"

static s_record_pool port_clumps;
static s_clump port_clump;
static s_structure_bsp_tag port_map;
static s_object_common_datum port_object;
static s_record_pool port_objects;
static s_object_header_datum port_header;
static int port_given, port_asked;
s_record_pool *g_object_headers = &port_objects;
s_object_search_marks g_object_search_marks;
s_record_pool *g_clumps = &port_clumps;
s_structure_bsp_tag *g_loaded_level_section = &port_map;

/* the clump's list of props is empty: nothing to sort */
extern "C" void __cdecl port_qsort(void *, size_t, size_t, int (__cdecl *)(void const *, void const *))
{
}

/* one object, in no cluster (index -1) */
s_object *object_advance_walk(s_object_table_cursor *iterator)
{
	if (port_given)
		return NULL;
	port_given = 1;
	iterator->object_index = 0x10000; /* Slot zero with a nonzero identifier in the upper half. */
	return (s_object *)&port_object;
}

s_object *object_try_get(long, dword)
{
	port_asked++;
	return NULL;
}

/* leaves the stack below it zero, or every bit set */
static __declspec(noinline) void port_fill_stack(int value)
{
	byte volatile room[0xc00];
	for (int i = 0; i < (int)sizeof(room); i++)
		room[i] = (byte)value;
}

static void port_test(void)
{
	port_clumps.data = (byte *)&port_clump;
	port_objects.data = (byte *)&port_header;
	port_header.object = &port_object;
	port_object.first_child_index = port_object.next_sibling_index = NONE;
	port_object.location.cluster_index = NONE;
	port_map.cluster_count = 64;
	port_clump.first_prop = port_clump.first_actor_index = NONE;
	port_clump.minimum_prop_priority = 1;
	for (int value = 0; value < 2; value++)
	{
		port_given = port_asked = 0;
		port_fill_stack(value ? 0xff : 0);
		clump_update_prop_list(0);
		printf("an object in no cluster is looked at %d times (the console once)\n", port_asked);
		port_check(port_asked == 1, "an object in no cluster is looked at");
	}
}
