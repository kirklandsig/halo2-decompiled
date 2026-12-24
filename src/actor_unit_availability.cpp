// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"

/* the actor's control of its unit */

/* whether the actor's unit can act (unit_animation_blocks_new_action) */
// @retail 0x1f50e0
bool actor_has_uninterruptible_animation(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unknown018 != NONE && unit_animation_blocks_new_action(actor->unknown018))
		return true;
	return false;
}
