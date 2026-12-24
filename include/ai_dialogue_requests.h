#ifndef AI_DIALOGUE_REQUESTS_H
#define AI_DIALOGUE_REQUESTS_H

/* what an actor's unit says or does when ai_dialogue_request_actor_line has no type
   (0x14 bytes, copied into the event ai_event_dispatch takes) */
struct s_ai_event_payload
{
	long message_type;
	long unknown04;
	long target_index;
	long joint_index;
	long unknown10;
};

struct s_ai_unit_event
{
	short stimulus_kind;
	short sound_type;
	s_ai_event_payload data;
};

/* has the unit of an actor start an event of the given type (or, with no
   type, the event in data); false when the actor has no unit */
bool __stdcall vocalization_request(short type, long unit_index, long target_index, long unknown, short unknown2, s_ai_event_payload const *data);
bool ai_dialogue_request_actor_line(short type, long actor_index, s_ai_event_payload const *data, long target_index, long unknown);

#endif
