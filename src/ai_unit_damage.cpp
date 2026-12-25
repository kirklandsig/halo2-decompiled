// @flags /O2 /arch:SSE /Gr
/* Tells the ai that a unit has been damaged. */

#include "base_definitions.h"
#include "props.h"
#include "unit_record.h"
#include "globals.h"
#include "havok_components.h"
#include "ai_unit_damage.h"
#include "ai.h"
#include "actor_props.h"
#include "game_allegiances.h"
#include "object_queries.h"
#include "actor_lifecycle.h"

struct s_prop_node;
struct s_prop_tracking_view;

// Credit the gunner unless the damage type is 9 or there is no gunner, then the driver or the unit.
// The victim's actor skips type 1 and delayed reports. Both can still restart the campaign timer
// for existing incidents if the source team can provoke the victim's team and decay is enabled.
// @retail 0x1c9c80
void ai_on_unit_damaged(long unit_index, long attacker_index, word damage_type, real amount, long direction, bool is_delayed_report)
{
 // The unused addresses match the original's code.
 (void)&damage_type;
 (void)&amount;
 (void)&direction;
 (void)&is_delayed_report;
 if (!g_ai_shared_state->active || !(amount >= 0.0f)) return;
 long source_index = ai_resolve_damage_source(attacker_index, damage_type != 9);
 s_unit_record *source_unit = (s_unit_record *)(source_index == NONE ? NULL : (byte *)havok_object_get(source_index));
 s_unit_record *unit = (s_unit_record *)havok_object_get(unit_index);
 // Unit fields at +0x12c, +0x138 and +0x13c identify the actor, team and player.
 if (source_unit && source_unit->actor_index != NONE)
 {
  long prop_reference_index = actor_find_known_prop(source_unit->actor_index, unit_index);
  if (prop_reference_index != NONE)
  {
   s_prop_datum *prop_reference = prop_ref_get(prop_reference_index);
   s_prop_tracking_view *tracking_view = prop_view_get_from_node((s_prop_node *)prop_reference);
   s_ai_prop *prop = prop_get(prop_reference->prop_index);
   // The attacker raises its estimate of the victim's attention and records damage on the shared prop.
   if (tracking_view) tracking_view->enemy_attention += 0.2f;
   prop->damage_taken += amount;
  }
  // For a nonhostile victim in a seat (+0x1fc), record the time and the controlling object
  // of its parent (+0x14) in the attacking player's AI record.
  if (source_unit->controlling_player != NONE && unit->parent_seat_index != NONE &&
      !game_is_team_hostile(source_unit->team, unit->team))
  {
   byte *player = (byte *)ai_player_get(source_unit->controlling_player);
   if (player)
   {
    *(long *)(player + 0x10) = g_game_time_globals->game_time;
    *(long *)(player + 0x14) = object_get_controlling_parent(unit->parent_index);
   }
  }
 }
 if (unit->actor_index != NONE)
 {
  if (!is_delayed_report && damage_type != 1)
   actor_on_damage(unit->actor_index, damage_type, source_index, amount, direction);
  if (source_unit) game_allegiance_restart_decay(source_unit->team, unit->team);
 }
}
