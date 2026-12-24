// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"

/* the actor's control of its unit */

/* whether the actor's unit can act (unit_animation_blocks_new_action) */
// @retail 0x1f50e0
bool actor_has_uninterruptible_animation(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unit_index != NONE && unit_animation_blocks_new_action(actor->unit_index))
		return true;
	return false;
}
