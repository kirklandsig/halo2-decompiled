// Tests which moving parts the game can bind to a path and how it converts points and directions for invalid part
// numbers. A character can walk on a moving part such as the floor of a lift. A path point gives the number of its
// part, or NONE for the ground. There is room for 100 parts. An invalid number leaves the point or direction unchanged.

#include "../../../src/path_node_bindings.cpp"
#include "../network_limits/limits.h"

enum { ROOM = 100, LIFT = 1 };

s_record_pool *g_object_headers;

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

static s_path_object_node node;
static s_path_object_sector_table table;

/* Returns the object index in the last slot after the game tries to bind the lift's floor to slot number.
   The last slot starts empty, with index NONE. */
static long last_has(short number)
{
	node.binding_index = number;
	g_path_node_bindings[ROOM - 1].object_index = NONE;
	path_bind_object_nodes(&table, LIFT);
	return g_path_node_bindings[ROOM - 1].object_index;
}

static void port_test(void)
{
	static s_record_pool objects;
	static s_object_header_datum headers[2];
	static s_path_object_sectors way;
	s_pathfinding_object *lift = (s_pathfinding_object *)memory_before_a_wall(sizeof(s_pathfinding_object));
	point3f const point = { 1.0f, 2.0f, 3.0f };
	vector3f const step = { 4.0f, 5.0f, 6.0f };
	point3f place;
	vector3f way_to;

	lift->type = _object_kind_machine;
	headers[LIFT].object = (s_object_common_datum *)lift;
	objects.data = (byte *)headers;
	g_object_headers = &objects;
	way.has_node_bindings = true;
	way.node_count = 1;
	way.nodes = &node;
	table.object_count = 1;
	table.objects = &way;
	g_path_node_bindings = (s_path_node_binding *)memory_before_a_wall(ROOM * sizeof(s_path_node_binding));

	limit_check(last_has(ROOM - 1) == LIFT && told == 0, "the part with number 99 has its place");
	limit_check(path_node_point_to_world(NONE, &point, &place) && place.y == 2.0f, "a point on the ground is in the world already");
	limit_check(last_has(ROOM) == NONE && told == 1, "the part with number 100 has none, and the limit is told");
	limit_check(last_has(-5) == NONE && last_has(30000) == NONE, "nor has one with another number");
	limit_check(!path_node_point_to_world(ROOM, &point, &place) && place.x == 1.0f, "a point on such a part stays as it is");
	limit_check(!path_node_point_from_world(30000, &point, &place) && place.z == 3.0f, "also on the way back");
	limit_check(!path_node_vector_to_world(ROOM, &step, &way_to) && way_to.i == 4.0f, "so does a direction");
	limit_check(!path_node_vector_from_world(30000, &step, &way_to) && way_to.k == 6.0f, "also on the way back");
}
