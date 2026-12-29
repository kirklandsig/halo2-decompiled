// Compares a regrouping actor's aim and gaze with GAME_BUILD on and off.
// With no target, only the GAME_BUILD form ignores the tracking record.
// @part a agree: a regrouping actor with a target
// @part b differ: a regrouping actor with none

#include "../../../src/ai/behaviors/actor_behavior_cover_regroup.cpp"
#include "numbers.h"

s_record_pool *g_actors, *g_prop_references, *g_clumps, *g_joint_states;
static long port_actors[2][sizeof(s_actor_view) / sizeof(long)];
static long port_view[sizeof(s_prop_view_fields) / sizeof(long)];

/* Return the same tracking record for every target. Without GAME_BUILD
   even NONE reaches this stub, so do not dereference the address
   computed from the missing target. */
s_prop_tracking_view *prop_view_get_from_ref(s_prop_ref *) { return (s_prop_tracking_view *)port_view; }

static void port_test(void)
{
	static s_record_pool actors, props;
	static byte nodes[2 * sizeof(s_prop_node_view)];
	s_actor_view *actor = (s_actor_view *)port_actors[0];

	actors.data = (byte *)port_actors;
	props.data = nodes;
	g_actors = &actors;
	g_prop_references = &props;
	for (int i = 0; i < 20000; i++)
	{
		s_joint_control_view list;
		s_prop_view_fields *view = (s_prop_view_fields *)port_view;
		bool none = i & 1;

		for (unsigned int j = 0; j < sizeof(port_actors) / sizeof(long); j++)
			((long *)port_actors)[j] = (long)port_step();
		for (int j = 0; j < (int)NUMBEROF(list.entries); j++)
			list.entries[j].actor_index = port_step() >> 31 ? 1 : NONE;
		/* Vary the record so a lookup with no target can change the result. */
		view->last_position_visibility = (short)(port_step() >> 30) - 1;
		*(byte *)&view->is_last_position_checked = (byte)(port_step() >> 31);
		actor->current_target_prop_ref_index = none ? NONE : i & 2 ? 1 : 0;
		actor_behavior_cover_regroup_control(0, 0, &list);
		long const found[] = { actor->aiming_mode, actor->aiming_direction_type,
			actor->wants_weapon_lowered, actor->looking_mode, actor->looking_direction_type,
			actor->looking_target.object_index, actor->unused_look_parameter };
		for (unsigned int j = 0; j < NUMBEROF(found); j++)
			port_put(none ? 'b' : 'a', false, 0, found[j]);
	}
}
