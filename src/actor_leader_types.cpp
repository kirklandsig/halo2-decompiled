// @flags /O2 /arch:SSE /Gr
/* Checks whether one actor's type can lead another actor's type. */

#include "base_definitions.h"
#include "slot_handler.h"

struct s_actor_type_definition
{
	char const *name;
	short unknown4;
	short leader_type;
};

extern s_actor_type_definition *g_actor_types_table[];

// Checks whether the second actor has the leader type specified for the first actor.
// @retail 0x277790
bool actor_can_follow_type(long actor_index, long other_actor_index)
{
	short leader_type = g_actor_types_table[actor_get(actor_index)->behavior_class]->leader_type;
	bool result = false;
	if (leader_type == actor_get(other_actor_index)->behavior_class)
		result = true;
	return result;
}
