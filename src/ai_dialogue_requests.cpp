// @flags /O2 /Gr
/* Requests for spoken lines on behalf of an actor or of a whole squad. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"

/* the unit of an actor, as ai_dialogue_request_actor_line reads it */
struct s_ai_dialogue_unit
{
	byte unknown000[0x12c];
	long actor_index;
};

struct s_ai_dialogue_unit_header
{
	byte unknown00[8];
	s_ai_dialogue_unit *object;
};

void __stdcall ai_event_dispatch(long actor_index, long unit_index, short mode, bool filter, s_ai_unit_event *event);

__declspec(noinline) bool ai_dialogue_request_actor_line(short type, long actor_index, s_ai_event_payload const *data, long target_index, long unknown);

// Requests a line of the given type from the actor's unit. With type NONE it sends the message in data to
// the actor's own clump instead, without a line. Returns false when the actor has no unit.
// @retail 0x1fb7e0
bool ai_dialogue_request_actor_line(short type, long actor_index, s_ai_event_payload const *data, long target_index, long unknown)
{
	bool result = false;
	long unit_index = actor_get(actor_index)->unit_index;

	if (unit_index != NONE)
	{
		if (type != NONE)
			return vocalization_request(type, unit_index, target_index, NONE, unknown, data);

		s_ai_dialogue_unit *unit = ((s_ai_dialogue_unit_header *)g_object_headers->data)[unit_index & 0xffff].object;
		s_ai_unit_event event;

		event.stimulus_kind = 0;
		event.sound_type = 1;
		event.data = *data;
		ai_event_dispatch(unit->actor_index, unit_index, true, 0, &event);
		result = true;
	}

	return result;
}

/* a squad (g_squads, 0x98 bytes), as ai_dialogue_request_squad_line reads it */
struct s_ai_dialogue_squad
{
	byte unknown00[0x76];
	char team;
	byte unknown77[0x98 - 0x77];
};

// Requests a line for the squad as a whole, without naming a speaker. Lines 0x77 and 0x78 are refused for a
// squad without a team or hostile to the players (team 1).
// @retail 0x1fb8a0
bool ai_dialogue_request_squad_line(long squad_index, short type)
{
	bool result = false;
	s_ai_dialogue_squad *squad = (s_ai_dialogue_squad *)(g_squads->data + (squad_index & 0xffff) * sizeof(s_ai_dialogue_squad));
	bool valid = true;

	if (type == 0x77 || type == 0x78)
	{
		short team = squad->team;

		if (team == NONE || team_is_enemy(team, 1))
			valid = false;
	}
	if (valid)
		result = vocalization_request(type, NONE, NONE, squad_index & 0xffff, NONE, NULL);
	return result;
}
