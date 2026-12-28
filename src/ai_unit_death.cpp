// @flags /O2 /arch:SSE /Gr
// Report deaths to the victim's clump (actors that share targets) and record incidents between allies.

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "globals.h"
#include "props.h"
#include "ai_unit_death.h"
#include "ai.h"
#include "game_allegiances.h"
#include "vocalization_queue.h"
#include "ai_event_dispatch.h"
#include "ai_clumps.h"
#include "damage.h"

enum
{
	_dialogue_unit_death = 0
};

// Clears the dead unit's queued speech, requests a death line and notifies the dead actor's clump.
// If an allied team killed an actor, the death line can carry a team incident. The allegiance system counts
// incidents, and enough of them can break the alliance. A notified clump passes the incident to that system
// without testing whether any individual actor can hear the line.
// @retail 0x1c95d0
void ai_on_unit_killed(long unit_index, long attacker_index, short damage_category, real amount)
{
	if (g_ai_shared_state->active)
	{
		s_slot_object_view *unit = object_get(unit_index);
		if (unit->actor_index != NONE || unit->player_index != NONE)
		{
			long killer_index = ai_resolve_damage_source(attacker_index, damage_category != _damage_category_driver_credit);
			bool has_incident = false;
			s_ai_event_payload incident_payload;

			// Check whether a kill crossed team lines within an alliance.
			if (unit->actor_index != NONE && killer_index != NONE)
			{
				s_actor_view *actor = actor_get(unit->actor_index);
				s_slot_object_view *killer = object_get(killer_index);
				if (unit->team != killer->team &&
					game_has_team_alliance(unit->team, killer->team))
				{
					// Keep both pool lookups written out for the original compiler.
					// The low word of each handle selects the clump or prop record.
					// counts_as_triple_incident first holds whether the victim's clump is outside combat.
					// Categories 3, 4 and 9 require a clump outside combat. An incident normally
					// counts three times outside combat and once otherwise. Category 3 counts once if it qualifies.
					bool counts_as_triple_incident = false;
					bool counts_as_incident = true;
					if (actor->clump_index != NONE)
						counts_as_triple_incident =
							((s_clump *)g_clumps->data)[actor->clump_index & k_record_pool_index_mask].state < _clump_combat;
					switch (damage_category)
					{
					case _damage_category_single_incident_outside_combat:
						if (!counts_as_triple_incident)
							counts_as_incident = false;
						counts_as_triple_incident = false;
						break;
					case _damage_category_triple_incident_outside_combat:
					case _damage_category_driver_credit:
						if (!counts_as_triple_incident)
							counts_as_incident = false;
						break;
					}
					if (counts_as_incident)
					{
						incident_payload.message_type = _ai_message_team_incident;
						incident_payload.stalk_prop_ref_index = NONE;
						incident_payload.attacker_team = killer->team;
						incident_payload.victim_team = unit->team;
						// This gives _incident_triple or _incident_single.
						incident_payload.incident_type = counts_as_triple_incident != 0;
						has_incident = true;
					}
				}
			}

			// Clear the victim's pending lines, or both sides' queues for a player, before requesting the death line.
			vocalization_queue_remove_speaker(unit_index);
			if (unit->player_index != NONE)
				vocalization_on_player_death(unit_index);
			vocalization_request(_dialogue_unit_death, unit_index, killer_index, NONE, damage_category,
				has_incident ? &incident_payload : NULL);
			if (unit->actor_index != NONE)
			{
				// Send the death message even if the speech request failed.
				long actor_index = unit->actor_index;
				s_ai_event_payload death_payload = { _ai_message_ally_death, NONE };
				s_actor_view *actor = actor_get(actor_index);
				s_ai_unit_event event;
				event.stimulus_kind = _ai_stimulus_message;
				event.sound_type = _ai_sound_dialogue;
				event.data = death_payload;
				ai_event_dispatch(actor_index, unit_index, _ai_dispatch_own_clump, k_apply_hearing_test, &event);

				// Credit up to one unit of damage to the clump's shared record (prop) for the killer,
				// if it already has one.
				long clump_index = actor->clump_index;
				if (clump_index != NONE)
				{
					long prop_index = clump_find_object_prop(clump_index, killer_index);
					if (prop_index != NONE)
					{
						s_ai_prop *prop = &((s_ai_prop *)g_props->data)[prop_index & k_record_pool_index_mask];
						prop->damage_to_clump += amount > 1.0f ? 1.0f : amount;
					}
				}
			}
		}
	}
}
