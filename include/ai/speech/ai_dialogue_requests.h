/* Requests for spoken lines by actors and squads, and the event record that ai_event_dispatch
   delivers to actors. An event is gunfire, an impact, an explosion, a cue to look at the source or a
   message. Messages bring listeners reports, invitations and news of a death, with or without speech. */

#ifndef AI_DIALOGUE_REQUESTS_H
#define AI_DIALOGUE_REQUESTS_H

#include "layout_checks.h"

/* Message types 2 and 4 count as handled without changing the listener.
   Their subjects are unknown. */
enum
{
	_ai_message_none = 0,
	_ai_message_team_incident = 1,
	_ai_message_handled_no_change_2 = 2,
	_ai_message_report_object = 3,
	_ai_message_handled_no_change_4 = 4,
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

/* Events that more than one file names. The number selects a group of rules in the dialogue tag. */
enum
{
	_dialogue_vehicle_upright = 0x55, /* a vehicle lands upright after a jump, or seems about to */
	_dialogue_reached_cover = 0x8a,
	_dialogue_ranged_attack = 0x96,
	_dialogue_allegiance_change = 0xc2,
	_dialogue_alliance_at_peace = 0xc4
};

/* The speaker can send this message to listeners with a line. In an object report,
   target_index names the object. An invitation to act together starts at target_index and uses
   the last 12 bytes for the behavior type, joint index and expiration tick. */
struct s_ai_event_payload
{
	long message_type;
	long stalk_prop_ref_index; /* The stalking leader's link to the group's record of the target. */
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
		short incident_type; /* How often the kill of an ally counts toward the end of the alliance, once for
			_incident_single and three times for _incident_triple (game_allegiances.h). ai_on_unit_killed makes
			the choice. Damage category 3 counts once if it qualifies as an incident. */
	};
	long invitation_expiration_time; /* Game tick, only for a joint invitation. */
};
CHECK_SIZE(s_ai_event_payload, 0x14);

/* The dispatcher uses stimulus_kind to choose a reaction and sound_type to test hearing.
   Only messages use data as a dialogue payload. Projectile events keep their own history here. */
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

/* Returns true if the chosen speaker accepts an immediate line or the line enters the queue.
   The dialogue rules choose the line and speaker for the event. They know the two objects
   as the event's target and source. With event_target_index set to NONE, the squad or group
   named by ai_index supplies the speaker. The rules can test event_detail, such as the damage type.
   Disabled or silenced voices cannot submit a line. */
bool __stdcall vocalization_request(short event_type, long event_target_index, long event_source_index, long ai_index,
	short event_detail, s_ai_event_payload const *listener_event);

/* Return true if a spoken line is accepted immediately or queued, or if a silent message is dispatched.
   Return false if the actor has no unit. For event_type NONE, require a non-NULL listener_event
   and dispatch it to the actor's clump (the group that shares its targets) without a hearing test.
   Dispatch succeeds even if nobody receives the message. */
bool ai_dialogue_request_actor_line(short event_type, long actor_index, s_ai_event_payload const *listener_event,
	long source_object_index, long event_detail);

/* Returns true if the squad's line is accepted immediately or queued.
   The dialogue rules choose the speaker. A squad order with dialogue number zero requests no line.
   Otherwise event_type is the dialogue number plus k_order_dialogue_base (scenario_squads.h).
   Dialogue numbers 9 and 10 require a squad with a team that is not hostile to the players (k_ai_player_team). */
bool __fastcall ai_dialogue_request_squad_line(long squad_index, short event_type);

#endif
