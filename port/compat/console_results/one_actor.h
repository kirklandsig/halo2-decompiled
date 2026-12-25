/* port/compat/console_results/one_actor.h: one actor and one record of what it knows of another, both of zeros but for
   what a test sets. The record has no part for what is seen of the other. */

s_record_pool *g_actors, *g_prop_references;
short g_actor_behavior_result_none = NONE, g_actor_behavior_result_continue;
static s_actor_view port_actor;
static s_prop_node_view port_node;

s_prop_tracking_view *prop_view_get_from_node(s_prop_node *) { return NULL; }

/* TARGET: the actor's target is the one record, or nobody (NONE) */
static void port_make_actor(long target)
{
	static s_record_pool actors, props;

	actors.data = (byte *)&port_actor;
	props.data = (byte *)&port_node;
	g_actors = &actors;
	g_prop_references = &props;
	port_actor.prop_ref_index = target;
	port_node.view_index = NONE;
}
