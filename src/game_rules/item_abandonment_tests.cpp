// @flags /O2 /arch:SSE /Gr
/* An approaching player can delay the removal of an abandoned item.
   A flag, bomb or ball that falls below the level's height limit can return home. */

#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "item_abandonment_tests.h"
#include "player_spawn_influences.h"
#include "simulation_entity_create.h"
#include "player_queries.h"
#include "vector_angle_and_perpendicular.h"
#include "items.h"
#include "data_array.h"
#include "object_datum.h"

#define k_approach_distance_squared 100.0f
#define k_approach_speed_squared 2.25f
#define k_approach_angle_radians 0.2617994f

// Returns true if a player less than 10 units away moves faster than 1.5 units per second
// and less than 15 degrees off a direct approach to the object. The test ignores height
// and vertical speed. An approaching player can delay removal of abandoned items,
// but an ordinary weapon without ammunition gets no such protection.
// @retail 0x161cd0
bool object_has_approaching_player(long object_index)
{
	s_player_iterator iterator;
	point3f position;
	bool result = false;

	object_get_world_position(object_index, &position);
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	// The iterator takes its storage as longs. Even a player who left counts while the unit exists.
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		long unit_index = iterator.player->unit_index;
		s_object_common_datum *unit = OBJECT_DATUM_AT(unit_index);
		vector3f direction;
		vector3f velocity = unit->linear_velocity;
		point3f unit_position;

		object_get_world_position(unit_index, &unit_position);
		direction.i = position.x - unit_position.x;
		direction.j = position.y - unit_position.y;
		direction.k = 0.0f;
		velocity.k = 0.0f;
		if (direction.i * direction.i + direction.j * direction.j < k_approach_distance_squared &&
			velocity.i * velocity.i + velocity.j * velocity.j > k_approach_speed_squared &&
			vector3f_angle_between(&velocity, &direction) < k_approach_angle_radians)
		{
			result = true;
			break;
		}
	}
	return result;
}

/* Returns true if the item is below the height at which the level treats it as lost.
   A carried item uses the head marker of its carrier or a parent of the carrier.
   If the search finds no marker, it uses the carrier's first node.
   A loose item uses its own world position.
   The first spawn settings entry gives this height, called the kill plane.
   A zero height disables the test. The item index check rejects zero and lets NONE through. */
// @retail 0x162b90
bool item_is_below_kill_plane(long item_index)
{
	bool result = false;
	s_scenario_spawn_settings_view *scenario = (s_scenario_spawn_settings_view *)g_scenario;

	if (scenario->count > 0)
	{
		s_spawn_influence_settings *kill_plane = scenario->settings;

		if (kill_plane->kill_plane_height != 0.0f && item_index)
		{
			point3f position;

			item_get_position_or_carrier_head(item_index, &position);
			if (kill_plane->kill_plane_height > position.z)
			{
				result = true;
			}
		}
	}
	return result;
}
