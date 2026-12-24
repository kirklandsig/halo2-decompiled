/* How the ai asks for a spoken line or sends an event: the event that ai_event_dispatch passes to other
   actors, and the calls that request a line. */

#ifndef AI_DIALOGUE_REQUESTS_H
#define AI_DIALOGUE_REQUESTS_H

/* A message to other actors (0x14 bytes). The message types are 1 a team harmed another (then the words at
   target_index hold the two teams, and joint_index the kind of incident), 3 report of the object target_index,
   5 invitation to a joint behavior, 6 death of the sender. */
struct s_ai_event_payload
{
	long message_type;
	long unknown04;
	long target_index;
	long joint_index;
	long unknown10;
};

/* An event that others may hear. stimulus_kind is 0 message (in data), 1 shot, 2 projectile impact,
   3 detonation, 4 something to look at; sound_type tells how far it is heard. */
struct s_ai_unit_event
{
	short stimulus_kind;
	short sound_type;
	s_ai_event_payload data;
};

/* The first requests a line of the given type, spoken by the unit if one is given. The second does so for the
   unit of an actor or, with type NONE, sends the message in data without a line; it is false when the actor has
   no unit. */
bool __stdcall vocalization_request(short type, long unit_index, long target_index, long unknown, short unknown2, s_ai_event_payload const *data);
bool ai_dialogue_request_actor_line(short type, long actor_index, s_ai_event_payload const *data, long target_index, long unknown);

#endif
