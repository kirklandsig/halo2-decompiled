// @flags /O2 /arch:SSE /Gr
/* Which type of actor may lead which: every actor type names one type as its leader. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_leader_types.h"
#include "actor_props.h"

struct s_actor_type_definition
{
	char const *name;
	short unknown4;
	short leader_type;
};

// Tells whether the second actor is of the type that leads the type of the first.
// @retail 0x277790
bool actor_can_follow_type(long actor_index, long other_actor_index)
{
	short leader_type = g_actor_types_table[actor_get(actor_index)->behavior_class]->leader_type;
	bool result = false;
	if (leader_type == actor_get(other_actor_index)->behavior_class)
		result = true;
	return result;
}
