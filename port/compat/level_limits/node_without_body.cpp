// Tests which vehicle body a rider pushes when getting in or out. The game returns the last rigid body that has
// any model bodies, or NONE if there is no such body. The seat's node does not change the answer. On the console a
// search for that node's body, whose result nothing uses, can run forever if the seat's node
// has a parent and neither node has a body.

#include "../../../src/physics/physlib_components.cpp"
#include "../network_limits/limits.h"

enum { NODES = 4, WITH_BODY = 1, BODIES = 3 };

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;

static void port_test(void)
{
	static s_record_pool objects;
	static s_object_header_datum header;
	static s_tag_instance tags[3];
	static s_physics_model_tag physics;
	static s_physics_rigid_body link;
	static s_physics_model_node nodes[NODES];
	static s_physlib_component_rigid_body bodies[BODIES];
	s_physlib_component *component = (s_physlib_component *)memory_before_a_wall(sizeof(s_physlib_component));

	limit_seconds(3);
	/* The object, its definition (tag 0), the definition's model (tag 1) and that one's physics model (tag 2). */
	// Each readable prefix ends just after the index that leads to the next record.
	header.object = (s_object_common_datum *)memory_before_a_wall(
		offsetof(s_object_common_datum, definition_index) + sizeof(long));
	objects.data = (byte *)&header;
	g_object_headers = &objects;
	tags[0].bytes = memory_before_a_wall(offsetof(s_object_definition, model_tag_index) + sizeof(long));
	tags[1].bytes = memory_before_a_wall(offsetof(s_model_tag_view, physics_model_index) + sizeof(long));
	((s_object_definition *)tags[0].bytes)->model_tag_index = 1;
	((s_model_tag_view *)tags[1].bytes)->physics_model_index = 2;
	tags[2].bytes = (byte *)&physics;
	g_tag_instances = tags;
	/* The nodes are a chain, and the second alone has a body. */
	physics.body_count = 1;
	physics.rigid_bodies = &link;
	physics.node_count = NODES;
	physics.physics_nodes = nodes;
	link.node_index = WITH_BODY;
	for (long i = 0; i < NODES; i++)
		nodes[i].parent = (short)(i - 1);
	component->rigid_bodies.data = bodies;
	component->rigid_bodies.size = BODIES;
	bodies[1].model_body_count = 1;

	limit_check(physlib_component_last_mapped_body(component, WITH_BODY) == 1, "the body is found for the node that has one");
	limit_check(physlib_component_last_mapped_body(component, WITH_BODY + 1) == 1, "for its child");
	limit_check(physlib_component_last_mapped_body(component, 0) == 1, "for the first node");
	limit_check(physlib_component_last_mapped_body(component, WITH_BODY + 2) == 1, "and for a node two below it");
	bodies[1].model_body_count = 0;
	limit_check(physlib_component_last_mapped_body(component, WITH_BODY) == NONE, "one without bodies of the model has none");
}
