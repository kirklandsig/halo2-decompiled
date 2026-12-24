// @flags /O2 /arch:SSE /Gr
// What the ai follows of the players and their vehicles each tick: the seats it keeps free for them, and
// lines for a landing after a long jump or a vehicle that has turned over.
#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "ai_dialogue_requests.h"
#include <math.h>

void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);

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

// The reservation of the seat that a player has left runs out only while the player is 3 units or more away
// from the vehicle. For a player who drives, requests line 0x55 when the vehicle lands upright after more
// than a second in the air, and line 0x57 once when it is upside down. ai_player + 0x18 keeps the vehicle's
// ticks in the air from the last update. It is read as a signed byte, so after more than 127 ticks in the
// air the landing goes unnoticed. ai_player + 0x19 tells that line 0x57 was requested.
// @retail 0x1c81c0
void ai_players_update_vehicles()
{
 long ai_player_index = 0;
 long ai_players_left = 2;
 do
 {
  s_ai_player *ai_player = &g_ai_player_records[ai_player_index];
  if (ai_player->player_index != NONE)
  {
   byte *player = g_player_records->data + (ai_player->player_index & 0xffff) * 0x21c;
   if (*(long *)(player + 0x2c) != NONE)
   {
    byte *unit = (byte *)havok_object_get(*(long *)(player + 0x2c));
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
     if (*(long *)(vehicle + 0x248) == *(long *)(player + 0x2c))
     {
      if (vehicle[0x34f] > 0 && (signed char)((byte *)ai_player)[0x18] > g_game_time_globals->ticks_per_second && up.k > 0.7071067690849304f)
       vocalization_request(0x55, *(long *)(player + 0x2c), NONE, NONE, NONE, NULL);
      else if (up.k < 0.0f && !((byte *)ai_player)[0x19])
       ((byte *)ai_player)[0x19] = vocalization_request(0x57, *(long *)(player + 0x2c), NONE, NONE, NONE, NULL);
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
