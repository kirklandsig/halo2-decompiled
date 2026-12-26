// @flags /O2 /arch:SSE /Gr
/* The removal of all projectiles, which the start of a cutscene uses to clear the scene. */

#include "object_kinds.h"
#include "object_iterator.h"
#include "globals.h"
#include "projectile_cleanup.h"
#include "object_deletion.h"
#include "game_loop.h"

struct s_projectile_cleanup_iterator
{
	s_object *datum;
	s_object_table_cursor iterator;
};

// Only distributed clients leave deletion to the host. Synchronous clients run the same cleanup.
// Projectiles are marked for deletion and freed later.
// @retail 0xf8190
void projectile_delete_all(void)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_projectile_cleanup_iterator projectiles;
		object_iterator_new(&projectiles.iterator, k_object_projectile_flag, 0);
		while ((projectiles.datum = object_advance_walk(&projectiles.iterator)) != NULL)
			object_request_deletion(projectiles.iterator.object_index);
	}
}
