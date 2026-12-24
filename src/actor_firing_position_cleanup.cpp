// @flags /O2 /Gr
/* ACTOR_FIRING_POSITION_CLEANUP.CPP: a lifecycle callback (entry 58, dispose) */

#include "base_definitions.h"
#include "globals.h"

// Frees the firing position owner table through its allocator and clears the global pointer.
// @retail 0x1c79c0
void ai_free_position_owner_table(void)
{
	g_557c6c->allocator->deallocate(g_557c6c);
	g_557c6c = 0;
}
