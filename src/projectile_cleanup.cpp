// @flags /O2 /arch:SSE /Gr
/* The removal of all projectiles, which the start of a cutscene uses to clear the scene. */

#include "object_kinds.h"
#include "object_iterator.h"
#include "globals.h"
#include "projectile_cleanup.h"
#include "object_deletion.h"

enum
{
	_simulation_network_client = 4
};

struct s_projectile_cleanup_iterator
{
	s_object *datum;
	s_object_table_cursor iterator;
};

// Clients leave the cleanup to the host.
// @retail 0xf8190
void projectile_delete_all(void)
{
	if (g_current_game->simulation_mode != _simulation_network_client)
	{
		s_projectile_cleanup_iterator iterator;
		object_iterator_new(&iterator.iterator, k_object_projectile_flag, 0);
		while ((iterator.datum = object_advance_walk(&iterator.iterator)) != NULL)
			object_request_deletion(iterator.iterator.object_index);
	}
}
