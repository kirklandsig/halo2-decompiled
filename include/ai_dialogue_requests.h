/* How the ai asks for a spoken line or sends an event: the event that ai_event_dispatch passes to other
   actors, and the calls that request a line. */

#ifndef AI_DIALOGUE_REQUESTS_H
#define AI_DIALOGUE_REQUESTS_H

#include "layout_checks.h"

enum
{
	_ai_message_none = 0,
	_ai_message_team_incident = 1,
	_ai_message_accepted_2 = 2,
	_ai_message_report_object = 3,
	_ai_message_accepted_4 = 4,
	_ai_message_joint_invitation = 5,
	_ai_message_ally_death = 6
};

enum
{
	_ai_stimulus_message = 0,
	_ai_stimulus_gunfire = 1,
	_ai_stimulus_projectile_impact = 2,
	_ai_stimulus_detonation = 3,
	_ai_stimulus_look_at_source = 4
};

enum { _ai_sound_dialogue = 1 };

// An object report uses target_index. A joint invitation starts at the same word.
// For a team incident, the attacker and victim each take half a word.
struct s_ai_event_payload
{
	long message_type;
	long unknown04;
	union
	{
		long target_index;
		struct
		{
			short attacker_team;
			short victim_team;
		};
	};
	union
	{
		long joint_index;
		short incident_type;
	};
	long unknown10;
};
CHECK_SIZE(s_ai_event_payload, 0x14);

// The stimulus selects the reaction. The sound type determines how far the event carries.
struct s_ai_unit_event
{
	short stimulus_kind;
	short sound_type;
	s_ai_event_payload data;
};
CHECK_SIZE(s_ai_unit_event, 0x18);
CHECK_OFFSET(s_ai_unit_event, data.attacker_team, 0xc);
CHECK_OFFSET(s_ai_unit_event, data.victim_team, 0xe);
CHECK_OFFSET(s_ai_unit_event, data.incident_type, 0x10);

/* Requests a line for a unit or, if unit_index is NONE, for the squad or group named by ai_index.
   The rules can test event_detail for details such as the damage type. */
bool __stdcall vocalization_request(short event_type, long unit_index, long target_index, long ai_index,
	short event_detail, s_ai_event_payload const *listener_event);

/* An actor needs a unit to request a line. Type NONE sends the message to its clump without speech. */
bool ai_dialogue_request_actor_line(short event_type, long actor_index, s_ai_event_payload const *listener_event,
	long target_index, long event_detail);

/* Requests a line for the squad as a whole, without naming a speaker. Lines 0x77 and 0x78 are refused for
   a squad without a team or hostile to the players (team 1). */
bool __fastcall ai_dialogue_request_squad_line(long squad_index, short event_type);

#endif
