// @flags /O2 /arch:SSE /Gr
/* Tells whether an actor's unit is too busy to start something new. */

#include "base_definitions.h"
#include "slot_handler.h"

/* whether the actor's unit plays an animation that blocks new actions; false for an actor without a unit */
// @retail 0x1f50e0
bool actor_has_uninterruptible_animation(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unit_index != NONE && unit_animation_blocks_new_action(actor->unit_index))
		return true;
	return false;
}
