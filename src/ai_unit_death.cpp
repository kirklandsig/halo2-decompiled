#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "globals.h"
#include <string.h>
// @flags /O2 /arch:SSE /Gr

struct s_ai_death_event_unit
{
 byte field_0[0x12c];
 long actor_index;
 byte field_130[8];
 short team;
 byte field_13a[2];
 long player_index;
};
struct s_ai_death_event_clump
{
 byte field_0[0x26];
 short alert_state;
 byte field_28[0x50 - 0x28];
};
struct s_ai_damage_prop
{
 byte field_0[0x2c];
 real damage_dealt;
 byte field_30[0xc4 - 0x30];
};
long ai_resolve_damage_source(long object_index, bool a);
bool game_has_team_alliance(short team_a, short team_b);
void vocalization_queue_remove_speaker(long object_index);
void __stdcall vocalization_on_player_death(long value);
void __stdcall ai_event_dispatch(long actor_index, long unit_index, short mode, bool filter, s_ai_unit_event *event);
long clump_find_object_prop(long clump_index, long prop_index);
extern s_record_pool *g_clumps;
/* reports an event from arg_1's responsible unit to the object's actor */
// @retail 0x1c95d0
void ai_on_unit_killed(long arg_0, long arg_1, short arg_2, real arg_3)
{
 if (g_ai_shared_state->active)
 {
  s_ai_death_event_unit *local_0 = (s_ai_death_event_unit *)object_get(arg_0);
  if (local_0->actor_index != NONE || local_0->player_index != NONE)
  {
   long local_1 = ai_resolve_damage_source(arg_1, arg_2 != 9);
   bool local_2 = false;
   s_ai_event_payload local_3;
   if (local_0->actor_index != NONE && local_1 != NONE)
   {
    s_actor_view *local_4 = actor_get(local_0->actor_index);
    s_ai_death_event_unit *local_5 = (s_ai_death_event_unit *)object_get(local_1);
    if (local_0->team != local_5->team &&
        game_has_team_alliance(local_0->team, local_5->team))
    {
     bool local_6 = false;
     bool local_7 = true;
     if (local_4->clump_object_index != NONE)
      local_6 = ((s_ai_death_event_clump *)g_clumps->data)[local_4->clump_object_index & 0xffff].alert_state < 3;
     switch (arg_2)
     {
     case 3:
      if (!local_6)
       local_7 = false;
      local_6 = false;
      break;
     case 4:
     case 9:
      if (!local_6)
       local_7 = false;
      break;
     }
     if (local_7)
     {
      local_3.message_type = 1;
      local_3.unknown04 = NONE;
      ((short *)&local_3.target_index)[0] = local_5->team;
      ((short *)&local_3.target_index)[1] = local_0->team;
      *(short *)&local_3.joint_index = local_6 != 0;
      local_2 = true;
     }
    }
   }
   vocalization_queue_remove_speaker(arg_0);
   if (local_0->player_index != NONE)
    vocalization_on_player_death(arg_0);
   vocalization_request(0, arg_0, local_1, NONE, arg_2, local_2 ? &local_3 : NULL);
   if (local_0->actor_index != NONE)
   {
    long actor_index = local_0->actor_index;
    s_ai_event_payload local_12 = { 6, NONE };
    s_actor_view *local_4 = actor_get(actor_index);
    s_ai_unit_event local_8;
    local_8.stimulus_kind = 0;
    local_8.sound_type = 1;
    local_8.data = local_12;
    ai_event_dispatch(actor_index, arg_0, true, 1, &local_8);
    long local_9 = local_4->clump_object_index;
    if (local_9 != NONE)
    {
     long local_10 = clump_find_object_prop(local_9, local_1);
     if (local_10 != NONE)
     {
      s_ai_damage_prop *local_11 = &((s_ai_damage_prop *)g_props->data)[local_10 & 0xffff];
      local_11->damage_dealt += arg_3 > 1.0f ? 1.0f : arg_3;
     }
    }
   }
  }
 }
}
