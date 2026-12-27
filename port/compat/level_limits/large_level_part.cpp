// Tests that the game refuses to load a level part if any one count exceeds its limit.
// A part can have 512 clusters, 512 portals of 64 points each, 1,024 instances, 64 background sounds
// and 64 sound environments.

#include "../../../src/map_tags_and_load_progress.cpp"
#include "../network_limits/limits.h"

enum { PART = 0, PORTALS = 512, LAST_PORTAL = PORTALS - 1 };

s_tag_instance *g_tag_instances;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }
void async_wait_until_done(bool volatile *, bool) {}
long __fastcall cache_file_queue_location_read(dword, long size, void *, dword *bytes_read, bool *, long, long)
{
	*bytes_read = size;
	return 0;
}

static s_structure_bsp_header header;
static s_structure_bsp_tag part;
static s_structure_portal portals[PORTALS + 1];
static s_tag_instance tags[1];

/* Returns true if the part loads with the given count. Restores the original count after the attempt. */
static bool loads_with(long &count, long number)
{
	long before = count;
	s_structure_bsp_reference reference;

	memset(&reference, 0, sizeof(reference));
	reference.address = &header;
	reference.bsp_tag_index = PART;
	reference.lightmap_tag_index = NONE;
	count = number;
	bool result = cache_files_load_structure_bsp(&reference);
	count = before;
	return result;
}

static void port_test(void)
{
	header.signature = 'sbsp';
	header.bsp_address = &part;
	g_tag_instances = tags;
	part.portals = portals;
	part.portal_count = PORTALS;

	limit_check(loads_with(part.cluster_count, 512), "512 clusters fit");
	limit_check(loads_with(part.instance_count, 1024), "1,024 instances fit");
	limit_check(loads_with(portals[LAST_PORTAL].vertex_count, 64), "a portal of 64 points fits");
	limit_check(loads_with(part.background_sound_count, 64), "64 background sounds fit");
	limit_check(loads_with(part.sound_environment_count, 64), "64 sound environments fit");
	limit_check(tags[PART].bytes == (byte *)&part && !told, "a part that fits is there, and the log says nothing");

	limit_check(!loads_with(part.cluster_count, 513), "one with 513 clusters is not loaded");
	limit_check(!loads_with(part.instance_count, 1025), "one with 1,025 instances is not loaded");
	limit_check(!loads_with(part.portal_count, PORTALS + 1), "one with 513 portals is not loaded");
	limit_check(!loads_with(portals[LAST_PORTAL].vertex_count, 65), "one with a portal of 65 points is not loaded");
	limit_check(!loads_with(part.background_sound_count, 65), "one with 65 background sounds is not loaded");
	limit_check(!loads_with(part.sound_environment_count, 65), "one with 65 sound environments is not loaded");
	limit_check(told > 0, "the log says so");
}
