#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "ai_dialogue_requests.h"
#include <math.h>
// @flags /O2 /arch:SSE /Gr

void object_get_facing_in_world(long arg_0, vector3f *arg_1, vector3f *arg_2);

PRIVATE inline real ai_point_distance(point3f const *arg_0, point3f const *arg_1)
{
 real local_0 = arg_0->x - arg_1->x;
 real local_1 = arg_0->y - arg_1->y;
 real local_2 = arg_0->z - arg_1->z;
 local_0 *= local_0;
 local_0 += local_1*local_1;
 local_0 += local_2*local_2;
 return (real)sqrt(local_0);
}

// Lets seat reservations lapse when players move away and requests dialogue on landings and rollovers.
// @retail 0x1c81c0
void ai_players_update_vehicles()
{
 long local_0 = 0;
 long local_1 = 2;
 do
 {
  s_ai_player *local_2 = &g_ai_player_records[local_0];
  if (local_2->player_index != NONE)
  {
   byte *local_3 = g_player_records->data + (local_2->player_index & 0xffff) * 0x21c;
   if (*(long *)(local_3 + 0x2c) != NONE)
   {
    byte *local_4 = (byte *)havok_object_get(*(long *)(local_3 + 0x2c));
    if (local_2->seat_reservation_ticks > 0 && local_2->unit_index != NONE)
    {
     byte *local_5 = (byte *)havok_object_get(local_2->unit_index);
     if (!(ai_point_distance((point3f *)(local_5 + 0x30), (point3f *)(local_4 + 0x30)) - *(real *)(local_5 + 0x3c) < 3.0f))
     {
      if (--local_2->seat_reservation_ticks <= 0)
      {
       local_2->unit_index = NONE;
       local_2->reserved_seat_index = NONE;
       local_2->seat_reservation_ticks = 0;
      }
     }
    }
    else local_2->seat_reservation_ticks = 0;
    if (*(short *)(local_4 + 0x1fc) != NONE && g_object_headers->data[(*(long *)(local_4 + 0x14) & 0xffff)*12 + 3] == 1)
    {
     long local_9 = *(long const volatile *)(local_4 + 0x14);
     byte *local_10 = (byte *)havok_object_get(local_9);
     vector3f local_11;
     vector3f local_12;
     object_get_facing_in_world(local_9, &local_12, &local_11);
     if (*(long *)(local_10 + 0x248) == *(long *)(local_3 + 0x2c))
     {
      if (local_10[0x34f] > 0 && (signed char)((byte *)local_2)[0x18] > g_game_time_globals->ticks_per_second && local_11.k > 0.7071067690849304f)
       vocalization_request(0x55, *(long *)(local_3 + 0x2c), NONE, NONE, NONE, NULL);
      else if (local_11.k < 0.0f && !((byte *)local_2)[0x19])
       ((byte *)local_2)[0x19] = vocalization_request(0x57, *(long *)(local_3 + 0x2c), NONE, NONE, NONE, NULL);
     }
     ((byte *)local_2)[0x18] = local_10[0x34c];
    }
    else
    {
     ((byte *)local_2)[0x18] = 0;
     ((byte *)local_2)[0x19] = 0;
    }
   }
  }
  ++local_0;
 }
 while (--local_1);
}
