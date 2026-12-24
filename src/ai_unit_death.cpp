// @flags /O2 /arch:SSE /Gr
/* Tells the ai that a unit has died. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "globals.h"
#include <string.h>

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

/* Reports the death of a unit that belongs to an actor or a player. Its waiting dialogue is dropped, a line
   about the death is asked for (type 0), the clump of its actor is told (message 6), and the damage, at most
   1, is added to what the clump knows the killer has dealt. If an ally has killed the unit of an actor, the
   line carries an incident between the teams (message 1) with the killer's team, the victim's team and the
   kind of incident: 1 when the clump is not in combat (alert below 3), else 0. Damage types 3, 4 and 9 give
   no incident in combat, and for type 3 the kind is always 0. */
// @retail 0x1c95d0
void ai_on_unit_killed(long unit_index, long attacker_index, short damage_type, real amount)
{
 if (g_ai_shared_state->active)
 {
  s_ai_death_event_unit *unit = (s_ai_death_event_unit *)object_get(unit_index);
  if (unit->actor_index != NONE || unit->player_index != NONE)
  {
   long killer_index = ai_resolve_damage_source(attacker_index, damage_type != 9);
   bool has_incident = false;
   s_ai_event_payload incident_payload;
   if (unit->actor_index != NONE && killer_index != NONE)
   {
    s_actor_view *actor = actor_get(unit->actor_index);
    s_ai_death_event_unit *killer = (s_ai_death_event_unit *)object_get(killer_index);
    if (unit->team != killer->team &&
        game_has_team_alliance(unit->team, killer->team))
    {
     bool is_outside_combat = false;
     bool counts_as_incident = true;
     if (actor->clump_object_index != NONE)
      is_outside_combat = ((s_ai_death_event_clump *)g_clumps->data)[actor->clump_object_index & 0xffff].alert_state < 3;
     switch (damage_type)
     {
     case 3:
      if (!is_outside_combat)
       counts_as_incident = false;
      is_outside_combat = false;
      break;
     case 4:
     case 9:
      if (!is_outside_combat)
       counts_as_incident = false;
      break;
     }
     if (counts_as_incident)
     {
      incident_payload.message_type = 1;
      incident_payload.unknown04 = NONE;
      ((short *)&incident_payload.target_index)[0] = killer->team;
      ((short *)&incident_payload.target_index)[1] = unit->team;
      *(short *)&incident_payload.joint_index = is_outside_combat != 0;
      has_incident = true;
     }
    }
   }
   vocalization_queue_remove_speaker(unit_index);
   if (unit->player_index != NONE)
    vocalization_on_player_death(unit_index);
   vocalization_request(0, unit_index, killer_index, NONE, damage_type, has_incident ? &incident_payload : NULL);
   if (unit->actor_index != NONE)
   {
    long actor_index = unit->actor_index;
    s_ai_event_payload death_payload = { 6, NONE };
    s_actor_view *actor = actor_get(actor_index);
    s_ai_unit_event event;
    event.stimulus_kind = 0;
    event.sound_type = 1;
    event.data = death_payload;
    ai_event_dispatch(actor_index, unit_index, true, 1, &event);
    long clump_index = actor->clump_object_index;
    if (clump_index != NONE)
    {
     long prop_index = clump_find_object_prop(clump_index, killer_index);
     if (prop_index != NONE)
     {
      s_ai_damage_prop *prop = &((s_ai_damage_prop *)g_props->data)[prop_index & 0xffff];
      prop->damage_dealt += amount > 1.0f ? 1.0f : amount;
     }
    }
   }
  }
 }
}
