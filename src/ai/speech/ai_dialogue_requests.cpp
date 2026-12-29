// @flags /O2 /Gr
/* Requests spoken lines for an actor or a whole squad.
   An actor can also send a message to its clump, the group that shares its targets, without speaking. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_record.h"
#include "squads.h"
#include "ai_script_commands.h"
#include "ai_team_sides.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "ai_event_dispatch.h"

// Event types of two lines that go with squad orders. An order's transition or area switch has a
// dialogue number in the scenario. Zero requests no line. For other numbers, the squad code adds
// 0x6e to get the event type. Only numbers 9 and 10 require a team that does not oppose the players.
enum
{
	_nonhostile_order_dialogue_9 = 0x77,
	_nonhostile_order_dialogue_10 = 0x78
};

// Requests speech or sends a silent message for an actor. Returns true if the line is
// accepted or queued, or the message is dispatched.
// This declaration keeps the request out of line in the original build.
__declspec(noinline) bool ai_dialogue_request_actor_line(short event_type, long actor_index,
	s_ai_event_payload const *listener_event,
	long source_object_index, long event_detail);

// Returns true if a spoken line is accepted immediately or queued, or if a silent message is dispatched.
// An actor without a unit gets neither. For speech, the dialogue rules treat the actor's unit as
// the event's target and source_object_index as its source. The rule for event_type chooses
// either of them or someone else, such as a nearby ally, to speak.
// With event_type NONE nobody speaks. The caller must supply listener_event. It goes without
// a hearing test to the actor's clump.
// Dispatch succeeds even if nobody receives the message.
// @retail 0x1fb7e0
bool ai_dialogue_request_actor_line(short event_type, long actor_index, s_ai_event_payload const *listener_event,
	long source_object_index, long event_detail)
{
	bool result = false;
	long unit_index = actor_get(actor_index)->unit_index;

	if (unit_index != NONE)
	{
		if (event_type != NONE)
			return vocalization_request(event_type, unit_index, source_object_index, NONE, event_detail, listener_event);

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

// Returns true if the squad's line is accepted immediately or queued.
// The dialogue rules choose the speaker. Some events require a squad with a team
// that is not hostile to the players.
// @retail 0x1fb8a0
bool ai_dialogue_request_squad_line(long squad_index, short event_type)
{
	bool result = false;
	s_squad_datum *squad = squad_get(squad_index);
	bool eligible = true;

	if (event_type == _nonhostile_order_dialogue_9 || event_type == _nonhostile_order_dialogue_10)
	{
		short team = squad->team;

		if (team == NONE || team_is_enemy(team, k_ai_player_team))
			eligible = false;
	}
	if (eligible)
	{
		// An AI index with only the low word set stands for a squad.
		result = vocalization_request(event_type, NONE, NONE, squad_index & k_ai_index_value_mask, NONE, NULL);
	}
	return result;
}
