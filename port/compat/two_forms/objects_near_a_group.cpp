// Checks which objects a group of actors (a clump) considers. A cluster is a region of the map.
// An object in a cluster counts if the cluster's visibility bit is set. The console also
// considers objects with no cluster.
// @part a agree: objects in a cluster
// @part b differ: objects in no cluster

#include "../../../src/ai/ai_clumps.cpp"
#include "numbers.h"

s_record_pool *g_actors, *g_clumps, *g_object_headers;
s_structure_bsp_tag *g_loaded_level_section;
s_object_search_marks g_object_search_marks;

/* nothing is kept (see below), so there is nothing to sort */
extern "C" void __cdecl port_qsort(void *, size_t, size_t, int (__cdecl *)(void const *, void const *)) {}
enum { k_test_objects = 64 };
/* The group reads each object through both views. */
static union
{
	s_slot_object_view slot;
	s_object_common_datum common;
} port_objects[k_test_objects];
static long port_actor[sizeof(s_actor_view) / sizeof(long)];
static bool port_looked_up[k_test_objects];
static dword port_visible[k_game_cluster_mask_words];
static int port_next;

void *actor_get_character_perception_settings(long) { return 0; }
/* Add the actor's visible clusters to the group's mask.
   The caller passes the group's mask as both the first input and
   the destination, so the stub reads it through destination. */
void bitset_or(dword const *, dword const *visibility, dword *destination, long bit_count)
{
	for (int i = 0; i < (bit_count + k_cluster_bit_mask) >> k_cluster_word_shift; i++)
		destination[i] |= visibility[i];
}
s_object *object_advance_walk(s_object_table_cursor *iterator)
{
	if (port_next == k_test_objects)
		return 0;
	iterator->object_index = port_next;
	return (s_object *)&port_objects[port_next++];
}
/* Records which objects the group starts to score. Returns no object
   so the candidate scores zero. */
s_object *object_try_get(long object_index, dword)
{
	port_looked_up[object_index] = true;
	return 0;
}

/* Returns a random cluster index from 0 to k_maximum_clusters - 1, scaled from a 32-bit draw. */
static short port_draw_cluster(void)
{
	return (short)(((unsigned __int64)port_step() * k_maximum_clusters) >> 32);
}

static void port_test(void)
{
	static s_record_pool actors, clumps, objects;
	static s_clump clump;
	static s_structure_bsp_tag structure;
	static s_object_header_view headers[k_test_objects];

	actors.data = (byte *)port_actor;
	clumps.data = (byte *)&clump;
	objects.data = (byte *)headers;
	g_actors = &actors;
	g_clumps = &clumps;
	g_object_headers = &objects;
	g_loaded_level_section = &structure;
	structure.cluster_visibility = port_visible;
	structure.cluster_count = k_maximum_clusters;
	for (int i = 0; i < k_test_objects; i++)
	{
		headers[i].object = (byte *)&port_objects[i];
		port_objects[i].common.first_child_index = NONE;
		port_objects[i].common.next_sibling_index = NONE;
	}
	for (int i = 0; i < 2000; i++)
	{
		clump.first_prop = NONE;
		clump.first_actor_index = 0;
		clump.minimum_prop_priority = 1; /* nothing is urgent enough to be kept */
		((s_actor_view *)port_actor)->next_clump_actor_index = NONE;
		((s_actor_view *)port_actor)->object_location.cluster_index = 0;
		for (int j = 0; j < k_game_cluster_mask_words; j++)
			port_visible[j] = (dword)port_step();
		for (int j = 0; j < k_test_objects; j++)
		{
			port_objects[j].common.location.cluster_index = j & 1 ? NONE : port_draw_cluster();
			port_looked_up[j] = false;
		}
		port_next = 0;
		port_dirty((long)port_step());
		clump_update_prop_list(0);
		for (int j = 0; j < k_test_objects; j++)
		{
			short cluster = port_objects[j].common.location.cluster_index;
			/* For cluster -1 the console reads bit 31 of the word before the visibility mask.
			   That word is the iterator signature, 0x86868686, so the bit is set. */
			long console = cluster == NONE ? 1 :
				(port_visible[cluster >> k_cluster_word_shift] >> (cluster & k_cluster_bit_mask)) & 1;
			port_put(cluster == NONE ? 'b' : 'a', true, console, port_looked_up[j]);
		}
	}
}
