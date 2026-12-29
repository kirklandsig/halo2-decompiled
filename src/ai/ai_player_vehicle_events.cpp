// @flags /O2 /arch:SSE /Gr
// Updates player seat reservations and requests dialogue when a driver's vehicle lands or tips over.
#include "base_definitions.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "physlib_components.h"
#include <stddef.h>
#include "ai_dialogue_requests.h"
#include <math.h>
#include "ai_player_vehicle_events.h"
#include "object_attachment.h"

enum
{
	_dialogue_vehicle_overturned = 0x57
};

#define k_seat_reservation_distance 3.0f
#define k_landing_up_cosine 0.70710677f

// Returns the distance between two points. The local distance_squared first holds
// the difference in x, then accumulates the squares of all three differences.
PRIVATE inline real ai_point_distance(point3f const *first_point, point3f const *second_point)
{
	real distance_squared = first_point->x - second_point->x;
	real y_difference = first_point->y - second_point->y;
	real z_difference = first_point->z - second_point->z;
	distance_squared *= distance_squared;
	distance_squared += y_difference * y_difference;
	distance_squared += z_difference * z_difference;
	return (real)sqrt(distance_squared);
}

// The saved airborne tick count and overturn request flag are accessed as bytes to match the original's code.
#define AI_PLAYER_BYTE(member) ((byte *)ai_player)[(long)offsetof(s_ai_player, member)]

// Expires seat reservations when players stay away and requests dialogue when a driver's vehicle lands or overturns.
// A reservation holds a vehicle seat for a player who got out or to whom an actor yielded it.
// Actors that are not the player's enemies leave a reserved seat free.
// @retail 0x1c81c0
void ai_players_update_vehicles()
{
	long ai_player_index = 0;
	long ai_players_left = MAXIMUM_AI_PLAYERS;
	do
	{
		s_ai_player *ai_player = &g_ai_player_records[ai_player_index];
		if (ai_player->player_index != NONE)
		{
			s_player_datum *player = PLAYER_DATUM_AT(ai_player->player_index);
			if (player->unit_index != NONE)
			{
				// The unit and vehicle views expose the seat and driver fields beyond the common object.
				// physlib_object_get finds any object by its index, with or without a physics body.
				s_unit_record *unit = (s_unit_record *)physlib_object_get(player->unit_index);

				// player->unit_index is the player's body. ai_player->reserved_vehicle_index is the reserved vehicle.
				// Pause the timer within three units of the vehicle's bounding sphere.
				if (ai_player->seat_reservation_ticks > 0 && ai_player->reserved_vehicle_index != NONE)
				{
					s_object_common_datum *reserved_vehicle = OBJECT_DATUM_AT(ai_player->reserved_vehicle_index);
					if (!(ai_point_distance(&reserved_vehicle->bounds_center, &unit->bounds_center) -
						reserved_vehicle->bounds_radius < k_seat_reservation_distance))
					{
						if (--ai_player->seat_reservation_ticks <= 0)
						{
							ai_player->reserved_vehicle_index = NONE;
							ai_player->reserved_seat_index = NONE;
							ai_player->seat_reservation_ticks = 0;
						}
					}
				}
				else
					ai_player->seat_reservation_ticks = 0;

				if (unit->parent_seat_index != NONE &&
					((s_object_header_datum *)g_object_headers->data)[unit->parent_index & k_object_pool_index_mask].type == _object_kind_vehicle)
				{
					// The parent index is read twice to match the original's code.
					long vehicle_index = *(long const volatile *)&unit->parent_index;
					s_vehicle_record *vehicle = (s_vehicle_record *)physlib_object_get(vehicle_index);
					vector3f up;
					vector3f forward;
					object_get_facing_in_world(vehicle_index, &forward, &up);
					if (vehicle->driver_index == player->unit_index)
					{
						// A landing requests _dialogue_vehicle_upright. It needs more than a second in the air and a
						// tilt under 45 degrees. The signed test excludes counts from 128 through 255.
						if (vehicle->contact_ticks > 0 &&
							(signed char)AI_PLAYER_BYTE(previous_airborne_ticks) > g_game_time_globals->ticks_per_second &&
							up.k > k_landing_up_cosine)
							vocalization_request(_dialogue_vehicle_upright, player->unit_index, NONE, NONE, NONE, NULL);
						else if (up.k < 0.0f && !AI_PLAYER_BYTE(overturn_line_requested))
							AI_PLAYER_BYTE(overturn_line_requested) =
								vocalization_request(_dialogue_vehicle_overturned, player->unit_index, NONE, NONE, NONE, NULL);
					}
					AI_PLAYER_BYTE(previous_airborne_ticks) = vehicle->airborne_ticks;
				}
				else
				{
					// A successful overturn request stays latched until an update finds the player outside a vehicle.
					AI_PLAYER_BYTE(previous_airborne_ticks) = 0;
					AI_PLAYER_BYTE(overturn_line_requested) = 0;
				}
			}
		}
		++ai_player_index;
	}
	while (--ai_players_left);
}

#undef AI_PLAYER_BYTE
