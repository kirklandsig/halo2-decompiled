// Tests that the game still binds a path node to a lift among the first 2,000 placed objects when the level reports
// more. The collection routine returns the full count but has room to store only the first 2,000 object indices.

#include "../../../src/ai/movement/path_node_bindings.cpp"
#include "record_pool_test.h"

enum { ROOM = k_path_placed_object_limit, LIFT = 1, FAR_MORE = 30000 };

s_record_pool *g_object_headers;
s_loaded_scenario *g_scenario;
s_structure_bsp_tag *g_loaded_level_section;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

static long placed_count, lift_place;

/* Fill the entire buffer, even past the reported count, so a caller that ignores the count can find a stray lift. */
long __fastcall path_collect_placed_objects(s_path_object_counts *, long *objects, long maximum_count)
{
	for (long i = 0; i < maximum_count; i++)
		objects[i] = i == lift_place ? LIFT : NONE;
	return placed_count;
}

/* Returns true if the game puts the lift in the first slot of g_path_node_bindings and leaves the second slot empty.
   The lift is at index place of the collected objects. The level reports count objects, so a lift at index count or
   above is not one of them. */
static bool finds(long place, long count)
{
	lift_place = place;
	placed_count = count;
	path_rebuild_node_bindings();
	return g_path_node_bindings[0].object_index == LIFT && g_path_node_bindings[1].object_index == NONE;
}

static void port_test(void)
{
	static s_object_header_datum headers[2];
	static s_loaded_scenario scenario;
	static s_pathfinding_sector_owner way;
	static s_path_object_node node;
	static s_path_object_sector_table table;
	static s_structure_bsp_tag level;
	s_pathfinding_object *lift = (s_pathfinding_object *)memory_before_a_wall(sizeof(s_pathfinding_object));

	lift->type = _object_kind_machine;
	headers[LIFT].object = (s_object_common_datum *)lift;
	g_object_headers = pool_of(headers);
	way.has_node_bindings = true;
	way.node_count = 1;
	way.nodes = &node;
	table.object_count = 1;
	table.objects = &way;
	level.pathfinding_count = 1;
	level.pathfinding = (s_pathfinding_data *)&table;
	g_loaded_level_section = &level;
	g_scenario = &scenario;
	g_path_node_bindings = (s_path_node_binding *)memory_before_a_wall(k_path_node_binding_count * sizeof(s_path_node_binding));

	limit_check(finds(0, 1) && finds(ROOM - 1, ROOM), "the way over the first lift and over the 2,000th is found");
	limit_check(!finds(5, 5), "one that the level does not have is not");
	limit_check(told == 0, "nothing is said");
	limit_check(finds(ROOM - 1, ROOM + 1) && told, "with one object more the lift is still found, and the limit is told");
	limit_check(finds(7, FAR_MORE), "so it is with many more");
}
