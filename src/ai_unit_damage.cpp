#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
// @flags /O2 /arch:SSE /Gr

struct s_prop_node;
struct s_prop_tracking_view;
struct s_ai_player;
long ai_resolve_damage_source(long arg_0, bool arg_1);
long actor_find_known_prop(long arg_0, long arg_1);
s_prop_tracking_view *prop_view_get_from_node(s_prop_node *arg_0);
bool game_is_team_hostile(short arg_0, short arg_1);
void game_allegiance_restart_decay(short arg_0, short arg_1);
s_ai_player *ai_player_get(long arg_0);
long object_get_controlling_parent(long arg_0);
void __stdcall actor_on_damage(long arg_0, word arg_1, long arg_2, real arg_3, long arg_4);

// Records damage to a tracked unit, alerts its actor to the attacker and resets the alliance incident timer.
// @retail 0x1c9c80
void ai_on_unit_damaged(long arg_0, long arg_1, word arg_2, real arg_3, long arg_4, bool arg_5)
{
 (void)&arg_2;
 (void)&arg_3;
 (void)&arg_4;
 (void)&arg_5;
 if (!g_ai_shared_state->active || !(arg_3 >= 0.0f)) return;
 long local_0 = ai_resolve_damage_source(arg_1, arg_2 != 9);
 byte *local_1 = local_0 == NONE ? NULL : (byte *)havok_object_get(local_0);
 byte *local_2 = (byte *)havok_object_get(arg_0);
 if (local_1 && *(long *)(local_1 + 0x12c) != NONE)
 {
  long local_3 = actor_find_known_prop(*(long *)(local_1 + 0x12c), arg_0);
  if (local_3 != NONE)
  {
   byte *local_4 = g_prop_references->data + (local_3 & 0xffff) * 0x3c;
   byte *local_5 = (byte *)prop_view_get_from_node((s_prop_node *)local_4);
   byte *local_6 = g_props->data + (*(long *)(local_4 + 8) & 0xffff) * 0xc4;
   if (local_5) *(real *)(local_5 + 0x54) += 0.2f;
   *(real *)(local_6 + 0x28) += arg_3;
  }
  if (*(long *)(local_1 + 0x13c) != NONE && *(short *)(local_2 + 0x1fc) != NONE &&
      !game_is_team_hostile(*(short *)(local_1 + 0x138), *(short *)(local_2 + 0x138)))
  {
   byte *local_7 = (byte *)ai_player_get(*(long *)(local_1 + 0x13c));
   if (local_7)
   {
    *(long *)(local_7 + 0x10) = g_game_time_globals->game_time;
    *(long *)(local_7 + 0x14) = object_get_controlling_parent(*(long *)(local_2 + 0x14));
   }
  }
 }
 if (*(long *)(local_2 + 0x12c) != NONE)
 {
  if (!arg_5 && arg_2 != 1)
   actor_on_damage(*(long *)(local_2 + 0x12c), arg_2, local_0, arg_3, arg_4);
  if (local_1) game_allegiance_restart_decay(*(short *)(local_1 + 0x138), *(short *)(local_2 + 0x138));
 }
}
