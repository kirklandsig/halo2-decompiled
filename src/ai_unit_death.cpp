// @flags /O2 /arch:SSE /Gr
// Report deaths to the victim's clump and record incidents between allied teams.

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

enum
{
	_damage_category_3 = 3,
	_damage_category_4 = 4,
	_damage_category_driver_credit = 9,
	_dialogue_unit_death = 0
};

// Clears the dead unit's queued speech, requests a death line and notifies the dead actor's clump.
// The death line carries any team incident. A notified clump passes it to the allegiance system
// without testing whether any individual actor can hear the line.
// @retail 0x1c95d0
void ai_on_unit_killed(long unit_index, long attacker_index, short damage_type, real amount)
{
	if (g_ai_shared_state->active)
	{
		s_slot_object_view *unit = object_get(unit_index);
		if (unit->actor_index != NONE || unit->player_index != NONE)
		{
			long killer_index = ai_resolve_damage_source(attacker_index, damage_type != _damage_category_driver_credit);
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
					// Categories 3, 4 and 9 require a clump outside combat. An incident normally
					// counts three times outside combat and once otherwise. Category 3 counts once if it qualifies.
					bool is_outside_combat = false;
					bool counts_as_incident = true;
					if (actor->clump_index != NONE)
						is_outside_combat =
							((s_clump *)g_clumps->data)[actor->clump_index & 0xffff].state < _clump_combat;
					switch (damage_type)
					{
					case _damage_category_3:
						if (!is_outside_combat)
							counts_as_incident = false;
						is_outside_combat = false;
						break;
					case _damage_category_4:
					case _damage_category_driver_credit:
						if (!is_outside_combat)
							counts_as_incident = false;
						break;
					}
					if (counts_as_incident)
					{
						incident_payload.message_type = _ai_message_team_incident;
						incident_payload.stalk_prop_ref_index = NONE;
						incident_payload.attacker_team = killer->team;
						incident_payload.victim_team = unit->team;
						incident_payload.incident_type = is_outside_combat != 0;
						has_incident = true;
					}
				}
			}

			// Clear the victim's pending lines, or both sides' queues for a player, before requesting the death line.
			vocalization_queue_remove_speaker(unit_index);
			if (unit->player_index != NONE)
				vocalization_on_player_death(unit_index);
			vocalization_request(_dialogue_unit_death, unit_index, killer_index, NONE, damage_type,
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

				// Credit up to one unit of damage to a killer the clump already knows.
				long clump_index = actor->clump_index;
				if (clump_index != NONE)
				{
					long prop_index = clump_find_object_prop(clump_index, killer_index);
					if (prop_index != NONE)
					{
						s_ai_prop *prop = &((s_ai_prop *)g_props->data)[prop_index & 0xffff];
						prop->damage_dealt += amount > 1.0f ? 1.0f : amount;
					}
				}
			}
		}
	}
}
