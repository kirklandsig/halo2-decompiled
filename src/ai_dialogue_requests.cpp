// @flags /O2 /Gr
/* Requests for spoken lines on behalf of an actor or of a whole squad. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_record.h"
#include "squads.h"
#include "ai_script_commands.h"
#include "ai_team_sides.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "ai_event_dispatch.h"

// Only these two event groups require a team that does not oppose the players.
enum
{
	_nonhostile_squad_event_77 = 0x77,
	_nonhostile_squad_event_78 = 0x78
};

// This declaration keeps the request out of line in the original build.
__declspec(noinline) bool ai_dialogue_request_actor_line(short event_type, long actor_index,
	s_ai_event_payload const *listener_event,
	long source_index, long event_detail);

// Requests a line of the given type with the actor's unit as the target. Returns false if the actor has no unit.
// With event_type NONE, sends the required listener_event without a hearing test to the actor's
// clump, the group that shares its targets.
// In that case true means the message was dispatched, even if nobody received it.
// @retail 0x1fb7e0
bool ai_dialogue_request_actor_line(short event_type, long actor_index, s_ai_event_payload const *listener_event,
	long source_index, long event_detail)
{
	bool result = false;
	long unit_index = actor_get(actor_index)->unit_index;

	if (unit_index != NONE)
	{
		if (event_type != NONE)
			return vocalization_request(event_type, unit_index, source_index, NONE, event_detail, listener_event);

		s_unit_record *unit = (s_unit_record *)OBJECT_DATUM_AT(unit_index);
		s_ai_unit_event event;

		event.stimulus_kind = _ai_stimulus_message;
		event.sound_type = _ai_sound_dialogue;
		event.data = *listener_event;
		ai_event_dispatch(unit->actor_index, unit_index, _ai_dispatch_own_clump, k_skip_hearing_test, &event);
		result = true;
	}

	return result;
}

// Requests a line for the whole squad and lets the dialogue rules choose the speaker.
// Some events require a squad with a team that is not hostile to the players.
// @retail 0x1fb8a0
bool ai_dialogue_request_squad_line(long squad_index, short event_type)
{
	bool result = false;
	s_squad_datum *squad = squad_get(squad_index);
	bool eligible = true;

	if (event_type == _nonhostile_squad_event_77 || event_type == _nonhostile_squad_event_78)
	{
		short team = squad->team;

		if (team == NONE || team_is_enemy(team, k_ai_player_team))
			eligible = false;
	}
	if (eligible)
		result = vocalization_request(event_type, NONE, NONE, squad_index & k_ai_index_value_mask, NONE, NULL);
	return result;
}
