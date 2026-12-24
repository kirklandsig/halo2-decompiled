// @flags /O2 /arch:SSE /Gr
/* Tells the ai that a unit has been damaged. */

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"

struct s_prop_node;
struct s_prop_tracking_view;
struct s_ai_player;
long ai_resolve_damage_source(long object_index, bool prefers_gunner);
long actor_find_known_prop(long actor_index, long object_index);
s_prop_tracking_view *prop_view_get_from_node(s_prop_node *node);
bool game_is_team_hostile(short team_a, short team_b);
void game_allegiance_restart_decay(short team_a, short team_b);
s_ai_player *ai_player_get(long player_index);
long object_get_controlling_parent(long object_index);
void __stdcall actor_on_damage(long actor_index, word type, long object_index, real amount, long direction);

// Reports damage to a unit. The gunner of an attacking vehicle counts as the source, or its driver for damage
// type 9. The source's actor pays more attention to the unit (+0x54) and its clump adds up the damage
// (+0x28). A player who hits a friendly unit in a seat has the time and the vehicle noted in the player's ai
// record. The unit's own actor reacts, except to damage type 1 or to a delayed report, and an alliance
// between the two teams starts its incident timer anew. In a unit, +0x12c is the actor, +0x138 the team,
// +0x13c the player, +0x14 the parent and +0x1fc the seat. The unused addresses match the original's code.
// @retail 0x1c9c80
void ai_on_unit_damaged(long unit_index, long attacker_index, word damage_type, real amount, long direction, bool is_delayed_report)
{
 (void)&damage_type;
 (void)&amount;
 (void)&direction;
 (void)&is_delayed_report;
 if (!g_ai_shared_state->active || !(amount >= 0.0f)) return;
 long source_index = ai_resolve_damage_source(attacker_index, damage_type != 9);
 byte *source_unit = source_index == NONE ? NULL : (byte *)havok_object_get(source_index);
 byte *unit = (byte *)havok_object_get(unit_index);
 if (source_unit && *(long *)(source_unit + 0x12c) != NONE)
 {
  long prop_reference_index = actor_find_known_prop(*(long *)(source_unit + 0x12c), unit_index);
  if (prop_reference_index != NONE)
  {
   byte *prop_reference = g_prop_references->data + (prop_reference_index & 0xffff) * 0x3c;
   byte *tracking_view = (byte *)prop_view_get_from_node((s_prop_node *)prop_reference);
   byte *prop = g_props->data + (*(long *)(prop_reference + 8) & 0xffff) * 0xc4;
   if (tracking_view) *(real *)(tracking_view + 0x54) += 0.2f;
   *(real *)(prop + 0x28) += amount;
  }
  if (*(long *)(source_unit + 0x13c) != NONE && *(short *)(unit + 0x1fc) != NONE &&
      !game_is_team_hostile(*(short *)(source_unit + 0x138), *(short *)(unit + 0x138)))
  {
   byte *player = (byte *)ai_player_get(*(long *)(source_unit + 0x13c));
   if (player)
   {
    *(long *)(player + 0x10) = g_game_time_globals->game_time;
    *(long *)(player + 0x14) = object_get_controlling_parent(*(long *)(unit + 0x14));
   }
  }
 }
 if (*(long *)(unit + 0x12c) != NONE)
 {
  if (!is_delayed_report && damage_type != 1)
   actor_on_damage(*(long *)(unit + 0x12c), damage_type, source_index, amount, direction);
  if (source_unit) game_allegiance_restart_decay(*(short *)(source_unit + 0x138), *(short *)(unit + 0x138));
 }
}
