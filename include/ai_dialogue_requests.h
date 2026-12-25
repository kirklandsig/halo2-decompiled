/* How the ai asks for a spoken line or sends an event: the event that ai_event_dispatch passes to other
   actors, and the calls that request a line. */

#ifndef AI_DIALOGUE_REQUESTS_H
#define AI_DIALOGUE_REQUESTS_H

enum
{
	_ai_message_none = 0,
	_ai_message_report_object = 3,
	_ai_stimulus_message = 0,
	_ai_sound_dialogue = 1
};

/* This 0x14-byte message uses type 1 for a team incident. The two halves of target_index hold
   the teams and the low half of joint_index holds the incident type. Type 3 reports an object
   in target_index, 5 invites actors to a joint behavior and 6 reports the sender's death.
   For types 2 and 4, ai_event_apply_message returns true without further action. */
struct s_ai_event_payload
{
	long message_type;
	long unknown04;
	long target_index;
	long joint_index;
	long unknown10;
};

/* An event that others may hear. stimulus_kind is 0 message (in data), 1 shot, 2 projectile impact,
   3 detonation, 4 something to look at; sound_type affects whether an actor hears it. */
struct s_ai_unit_event
{
	short stimulus_kind;
	short sound_type;
	s_ai_event_payload data;
};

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
