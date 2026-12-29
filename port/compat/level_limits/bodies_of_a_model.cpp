// Tests that an object gets no more bodies than the game has places for. An object gets at most one body for each node
// of its physics model, and one for the parts without a node. The first 32 stay and the rest are left out. The model
// lists its own bodies, of which several can move as one. An object whose model has more than 64 bodies or 256 nodes
// gets none.

#include "../../../src/physics/physlib_component_model_bodies.cpp"
#include "record_pool_test.h"

enum { PLACES = k_maximum_assembled_bodies, NODES = 80, BODIES = 80 };

s_record_pool *g_object_headers;
static s_physics_model_tag model;
static s_physics_rigid_body definitions[BODIES];
static s_physics_model_node nodes[NODES];
static s_physlib_component *component;
static long built, added, last_added, notes;

void port_game_note(char const *) { notes++; }
bool __fastcall object_model_bind_transforms(s_physics_node_matrices *matrices, long)
{
	matrices->physics_model_data = &model;
	return true;
}
s_physics_node_body_lists *__fastcall physics_model_build_node_body_lists(s_physics_node_body_lists *lists, long, bool)
{
	lists->node_count = model.node_count;
	for (long i = 0; i < model.node_count; i++)
		lists->lists[i].count = 0;
	lists->unlisted.count = 0;
	for (long i = 0; i < model.body_count; i++)
	{
		s_physics_node_body_list *list = definitions[i].node_index == NONE ? &lists->unlisted :
			&lists->lists[definitions[i].node_index];
		list->body_indices[list->count++] = (byte)i;
	}
	return lists;
}
/* Returns true and makes one body for a nonempty group. The group belongs to a node, or holds the parts
   without a node when node is NONE. An empty group returns false. The body's number serves as its address. */
bool __fastcall physlib_component_build_model_body(s_physlib_component *, s_physics_model_owner *, char const *, bool,
	long node, long *, dword *, s_physics_body_groups *groups, s_physlib_model_body_result *result)
{
	if ((node == NONE ? ((s_physics_node_body_lists *)groups)->unlisted.count :
		((s_physics_node_body_lists *)groups)->lists[node].count) == 0)
		return false;
	result->rigid_body = (c_physlib_rigid_body_view *)++built;
	result->model_body_count = 1;
	return true;
}
void __cdecl physlib_array_set_capacity(void *, long, long) {}
void __fastcall physlib_component_rigid_body_add(c_physlib_rigid_body_view *body, s_physlib_component *, byte const *,
	long, bool)
{
	added++;
	last_added = (long)body;
}
void __stdcall physlib_component_build_constraints(s_physlib_component *, s_physics_model_owner *) {}

/* Builds an object with one body per node, starting at the first node. If first_without_node is true,
   the first body has no node. Returns the number of bodies added, or NONE if that count or the number
   of the last body added differs from the number built. */
static long bodies_of(long body_count, bool first_without_node)
{
	model.body_count = body_count;
	for (long i = 0; i < body_count; i++)
		definitions[i].node_index = (short)(first_without_node ? i - 1 : i);
	built = added = last_added = notes = 0;
	component->flags = 0;
	physlib_component_build_from_model(component, false, false, false);
	return added == built && last_added == built ? added : NONE;
}

static void port_test(void)
{
	static s_object_header_datum header;

	component = (s_physlib_component *)memory_before_a_wall(sizeof(s_physlib_component));
	g_object_headers = pool_of(&header);
	model.rigid_bodies = definitions;
	model.node_count = NODES;
	model.physics_nodes = nodes;

	limit_check(bodies_of(1, false) == 1 && bodies_of(20, true) == 20 && notes == 0, "an object gets its model's bodies");
	limit_check(bodies_of(PLACES, false) == PLACES && notes == 0, "32 of them");
	limit_check(bodies_of(PLACES, true) == PLACES && notes == 0, "also if the first has no node");
	limit_check(bodies_of(PLACES + 1, false) == PLACES && notes == 1, "the 33rd is left out, and the game says so");
	limit_check(bodies_of(k_maximum_model_rigid_bodies, true) == PLACES && notes == 1, "of 64 the first 32 stay");
	limit_check(component->flags == k_physlib_component_uses_physics_model_flag, "the object has its physics model");
	limit_check(bodies_of(k_maximum_model_rigid_bodies + 1, true) == 0 && notes == 1,
		"one with 65 gets none, and the game says so");
	limit_check(component->flags == 0, "it is as an object without a physics model");
	model.node_count = k_maximum_physics_model_nodes + 1;
	limit_check(bodies_of(1, false) == 0 && notes == 1, "so is one with 257 nodes");
}
