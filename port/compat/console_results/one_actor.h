/* Provides the actor behavior tests with one actor and one target reference.
   Both start zeroed. The reference, port_node, links the actor to its target, which the game calls a prop.
   A tracking record holds an actor's own observations of a prop that it follows closely.
   The reference has no tracking record. */

s_record_pool *g_actors, *g_prop_references;
short g_actor_behavior_result_none = NONE, g_actor_behavior_result_continue;
static s_actor_view port_actor;
static s_prop_node_view port_node;

s_prop_tracking_view *prop_view_get_from_ref(s_prop_ref *) { return NULL; }

/* Sets up the actor and target reference pools and assigns the actor its target.
   A target of 0 selects the reference, and NONE leaves the actor without a target. */
static void port_make_actor(long target)
{
	static s_record_pool actors, props;

	actors.data = (byte *)&port_actor;
	props.data = (byte *)&port_node;
	g_actors = &actors;
	g_prop_references = &props;
	port_actor.current_target_prop_ref_index = target;
	port_node.tracking_index = NONE;
}
