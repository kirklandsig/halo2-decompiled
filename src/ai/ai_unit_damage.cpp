// @flags /O2 /arch:SSE /Gr
// What the AI learns from a hit on a unit. An actor is the AI side of a unit. A player can also
// control a unit that has one. The attacker and the victim can each have an actor.

#include "ai_unit_damage.h"
#include "actor_lifecycle.h"
#include "actor_props.h"
#include "ai.h"
#include "damage.h"
#include "game_allegiances.h"
#include "globals.h"
#include "physlib_components.h"
#include "object_queries.h"
#include "props.h"
#include "unit_record.h"

#define k_hit_attention_increase 0.2f

// Reports damage to a unit to the AI. Fresh and delayed reports can update the attacker's knowledge.
// They can also postpone the removal of an incident between allied teams. An incident is a hostile act
// that counts against a campaign alliance until it expires.
// Delayed reports carry peak recent damage and no direction.
// Only a fresh hit outside _damage_category_ignore_capacity_difficulty reaches the victim's actor.
// @retail 0x1c9c80
void ai_on_unit_damaged(long unit_index, long attacker_index, word damage_type, real amount, long direction_address,
	bool is_delayed_report)
{
	// The unused addresses match the original's code.
	(void)&damage_type;
	(void)&amount;
	(void)&direction_address;
	(void)&is_delayed_report;
	if (!g_ai_shared_state->active || !(amount >= 0.0f))
		return;

	// Credit the gunner when allowed, otherwise the driver or the unit itself.
	long source_index = ai_resolve_damage_source(attacker_index, damage_type != _damage_category_driver_credit);
	// physlib_object_get finds any object by its index, with or without a physics body.
	s_unit_record *source_unit = (s_unit_record *)(source_index == NONE ? NULL : (byte *)physlib_object_get(source_index));
	s_unit_record *unit = (s_unit_record *)physlib_object_get(unit_index);

	if (source_unit && source_unit->actor_index != NONE)
	{
		// A prop reference links the attacker to its group's record of the victim.
		long prop_reference_index = actor_find_known_prop(source_unit->actor_index, unit_index);
		if (prop_reference_index != NONE)
		{
			s_prop_ref *prop_reference = prop_ref_get(prop_reference_index);
			s_prop_tracking_view *tracking_view = prop_view_get_from_ref(prop_reference);
			s_ai_prop *prop = prop_get(prop_reference->prop_index);
			// The attacker raises its estimate of the victim's attention and records damage on the shared prop.
			if (tracking_view)
				tracking_view->enemy_attention += k_hit_attention_increase;
			prop->damage_from_clump += amount;
		}

		// If the credited unit has an actor and a player controls it, record a hit on a nonhostile seated unit
		// in the player's AI record if one exists. Store the time and the object the victim rides in, even if
		// the attacker has no prop for the victim. For a seat on a part added by the model variant, store the object
		// that the
		// part belongs to.
		if (source_unit->controlling_player != NONE && unit->parent_seat_index != NONE &&
			!game_is_team_hostile(source_unit->team, unit->team))
		{
			s_ai_player *player = ai_player_get(source_unit->controlling_player);
			if (player)
			{
				player->last_nonhostile_seat_hit_time = g_game_time_globals->game_time;
				player->last_nonhostile_seat_hit_parent_index = object_get_controlling_parent(unit->parent_index);
			}
		}
	}

	if (unit->actor_index != NONE)
	{
		if (!is_delayed_report && damage_type != _damage_category_ignore_capacity_difficulty)
			actor_on_damage(unit->actor_index, damage_type, source_index, amount, direction_address);
		if (source_unit)
			game_allegiance_restart_decay(source_unit->team, unit->team);
	}
}
