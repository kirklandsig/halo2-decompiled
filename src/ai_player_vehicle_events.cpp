// @flags /O2 /arch:SSE /Gr
// Updates player seat reservations and requests dialogue when a driver's vehicle lands or tips over.
#include "base_definitions.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "havok_components.h"
#include "ai_dialogue_requests.h"
#include <math.h>
#include "ai_player_vehicle_events.h"
#include "object_attachment.h"

// distance_squared holds the difference in x first.
PRIVATE inline real ai_point_distance(point3f const *first_point, point3f const *second_point)
{
 real distance_squared = first_point->x - second_point->x;
 real y_difference = first_point->y - second_point->y;
 real z_difference = first_point->z - second_point->z;
 distance_squared *= distance_squared;
 distance_squared += y_difference*y_difference;
 distance_squared += z_difference*z_difference;
 return (real)sqrt(distance_squared);
}

// The seat timer counts down only when the player's center is at least 3 units beyond the vehicle's
// bounding sphere. Drivers can trigger line 0x55 on contact within 45 degrees of upright after more
// than a second airborne, or line 0x57 while inverted.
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
    byte *unit = (byte *)havok_object_get(player->unit_index);
    if (ai_player->seat_reservation_ticks > 0 && ai_player->unit_index != NONE)
    {
     byte *reserved_vehicle = (byte *)havok_object_get(ai_player->unit_index);
     if (!(ai_point_distance((point3f *)(reserved_vehicle + 0x30), (point3f *)(unit + 0x30)) - *(real *)(reserved_vehicle + 0x3c) < 3.0f))
     {
      if (--ai_player->seat_reservation_ticks <= 0)
      {
       ai_player->unit_index = NONE;
       ai_player->reserved_seat_index = NONE;
       ai_player->seat_reservation_ticks = 0;
      }
     }
    }
    else ai_player->seat_reservation_ticks = 0;
    if (*(short *)(unit + 0x1fc) != NONE && g_object_headers->data[(*(long *)(unit + 0x14) & 0xffff)*12 + 3] == 1)
    {
     long vehicle_index = *(long const volatile *)(unit + 0x14);
     byte *vehicle = (byte *)havok_object_get(vehicle_index);
     vector3f up;
     vector3f forward;
     object_get_facing_in_world(vehicle_index, &forward, &up);
     if (*(long *)(vehicle + 0x248) == player->unit_index)
     {
      // The previous airborne count at offset 0x18 is read as signed, so 128 to 255 ticks miss the landing.
      // A successful request sets the byte at 0x19 to block retries until the unit is seen outside a vehicle.
      if (vehicle[0x34f] > 0 && (signed char)((byte *)ai_player)[0x18] > g_game_time_globals->ticks_per_second && up.k > 0.7071067690849304f)
       vocalization_request(0x55, player->unit_index, NONE, NONE, NONE, NULL);
      else if (up.k < 0.0f && !((byte *)ai_player)[0x19])
       ((byte *)ai_player)[0x19] = vocalization_request(0x57, player->unit_index, NONE, NONE, NONE, NULL);
     }
     ((byte *)ai_player)[0x18] = vehicle[0x34c];
    }
    else
    {
     ((byte *)ai_player)[0x18] = 0;
     ((byte *)ai_player)[0x19] = 0;
    }
   }
  }
  ++ai_player_index;
 }
 while (--ai_players_left);
}
