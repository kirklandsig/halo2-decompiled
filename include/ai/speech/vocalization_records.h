/* Dialogue rules choose a speaker and a line for an event. Each side queues the chosen recordings and keeps track of
   when it can use each line again.
   There are two sets of records. Start at s_vocalization_table for the dialogue tag with its events, rules and lines,
   and at s_vocalization_queue for the lines that wait in play. A line type is an index in the table's entries. */

#ifndef VOCALIZATION_RECORDS_H
#define VOCALIZATION_RECORDS_H

#include "unit_dialogue_state.h"
#include "layout_checks.h"
#include "ai_globals_definition.h"
#include "globals.h"

enum
{
	k_dialogue_seat_limit = 64,  /* most seats that a test of a vehicle's riders looks at */
	k_vocalization_type_limit = 500,
	/* The first two characters that a player can appear as. */
	k_first_player_representation = 0,
	k_second_player_representation = 1,
	/* The look of an actor at the other side of a line: its priority, and that its target is an object. */
	k_dialogue_look_priority = 0,
	_dialogue_look_at_object = 6,
	/* The subject of a rule. */
	_vocalization_subject_target = 0,
	_vocalization_subject_source = 1
};

/* That look lasts for the queued duration of the line plus the extra time, or this long for a line without a record. */
#define k_dialogue_look_seconds 1.5f
#define k_dialogue_look_extra_seconds 1.0f

/* Who speaks the line of a rule. The target and the source are the two sides of the event, and any other speaker is a
   bystander. A joint partner is another actor taking part in the target's joint behavior. The joint leader type
   restricts that choice to actors of the type that leads the target's type.
   A clump is a group of nearby actors on the same team. The target can compete with its own clump for the line. */
enum e_vocalization_speaker
{
	_speaker_target = 0,
	_speaker_source = 1,
	_speaker_nearby_nonenemy = 2,
	_speaker_none = 3,
	_speaker_nearby_enemy = 4,
	_speaker_vehicle_occupant = 5,
	_speaker_joint_partner = 6,
	_speaker_group = 7,
	_speaker_nearby_leader = 8,
	_speaker_joint_leader_type = 9,
	_speaker_clump = 10,
	_speaker_nearby_nonenemy_of_same_type = 11
};

/* One candidate in the list the event or reply builds for a weighted draw. */
struct s_vocalization_selection
{
	short line_type;  /* index in s_vocalization_table::entries */
	short unknown02;
	long speaker_index;
	long target_index;  /* subject of the line, or NONE */
	long sound_tag_index;
	real weight;
};
CHECK_SIZE(s_vocalization_selection, 0x14);
CHECK_OFFSET(s_vocalization_selection, weight, 0x10);

/* A line in the shared record pool. Its side's queue links records in order of scheduled start tick. */
struct s_vocalization_record
{
	byte salt[0x2];  /* The high half of the index distinguishes successive uses of a pool slot. */
	short line_type;
	long object_index;  /* speaker */
	long sound_tag_index;
	short side;
	byte reply_to_same_side;  /* on insertion this reply must immediately follow its parent */
	byte unknown0f[0x1];
	long requested_time;  /* game tick including the start delay */
	long scheduled_time;  /* game tick after resolving overlaps */
	short notification_delay_ticks;
	short post_playback_delay_ticks;
	short duration;  /* ticks of playback plus the pause afterwards */
	short allowed_delay_ticks;  /* maximum slip when scheduling. Playback checks the line definition again. */
	union
	{
		s_sound_permutation_choice permutation;
		short permutation_word;
	};
	short priority;
	s_vocalization_context context;
	byte has_started;  /* the queue has handed the line to the unit. The unit starts the sound on its next update. */
	byte listeners_notified;
	byte unknown42[0x2];
	long parent;  /* record this line answers, or NONE */
	byte marked_for_release;
	byte unknown49[0x3];
	long dialogue_name;  /* exclude this voice when choosing a reply */
	long next;  /* next record on this side, or NONE */
};
CHECK_SIZE(s_vocalization_record, 0x54);
CHECK_OFFSET(s_vocalization_record, line_type, 0x2);
CHECK_OFFSET(s_vocalization_record, object_index, 0x4);
CHECK_OFFSET(s_vocalization_record, sound_tag_index, 0x8);
CHECK_OFFSET(s_vocalization_record, side, 0xc);
CHECK_OFFSET(s_vocalization_record, reply_to_same_side, 0xe);
CHECK_OFFSET(s_vocalization_record, requested_time, 0x10);
CHECK_OFFSET(s_vocalization_record, scheduled_time, 0x14);
CHECK_OFFSET(s_vocalization_record, notification_delay_ticks, 0x18);
CHECK_OFFSET(s_vocalization_record, post_playback_delay_ticks, 0x1a);
CHECK_OFFSET(s_vocalization_record, duration, 0x1c);
CHECK_OFFSET(s_vocalization_record, allowed_delay_ticks, 0x1e);
CHECK_OFFSET(s_vocalization_record, permutation, 0x20);
CHECK_OFFSET(s_vocalization_record, permutation_word, 0x20);
CHECK_OFFSET(s_vocalization_record, priority, 0x22);
CHECK_OFFSET(s_vocalization_record, context, 0x24);
CHECK_OFFSET(s_vocalization_record, has_started, 0x40);
CHECK_OFFSET(s_vocalization_record, listeners_notified, 0x41);
CHECK_OFFSET(s_vocalization_record, parent, 0x44);
CHECK_OFFSET(s_vocalization_record, marked_for_release, 0x48);
CHECK_OFFSET(s_vocalization_record, dialogue_name, 0x4c);
CHECK_OFFSET(s_vocalization_record, next, 0x50);

/* One side of g_vocalization_queues. Clearing its lines preserves the cooldowns and the filter. */
struct s_vocalization_queue
{
	long cooldown_end_times[k_vocalization_type_limit];  /* first eligible game tick by line type */
	long first;  /* record index, or NONE for an empty queue */
	short count;
	byte unknown7d6[0x2];
	long filter_object_index;  /* if set, this object must speak or be the subject. NONE accepts all */
};
CHECK_SIZE(s_vocalization_queue, 0x7dc);
CHECK_OFFSET(s_vocalization_queue, cooldown_end_times, 0x0);
CHECK_OFFSET(s_vocalization_queue, first, 0x7d0);
CHECK_OFFSET(s_vocalization_queue, count, 0x7d4);
CHECK_OFFSET(s_vocalization_queue, filter_object_index, 0x7d8);

/* A flag of s_vocalization_reply. The rules of its event_type choose the reply, with the listener as the target of
   the event. */
enum { k_reply_from_event_rules_flag = 2 };

/* Who speaks a direct reply. The numbers differ from those of e_vocalization_speaker for the same speakers. */
enum e_reply_speaker
{
	_reply_nearby_nonenemy = 0,
	_reply_nearby_enemy = 1,
	_reply_listener = 2,
	_reply_joint_partner = 3,
	_reply_nearby_nonenemy_of_same_type = 4
};

/* One reply that a line can prompt. It names the line of the answer directly or leaves the choice to the rules of an
   event. */
struct s_vocalization_reply
{
	long reply_value;  /* copied to the temporary rule for a direct reply, where nothing reads it */
	byte flags;  /* the code tests only k_reply_from_event_rules_flag */
	byte unknown05[0x1];
	short line_type;  /* the line of a direct reply, or NONE to go by the flag */
	short speaker;  /* e_reply_speaker, for a direct reply */
	short event_type;  /* group of rules for the listener, or NONE */
};
CHECK_SIZE(s_vocalization_reply, 0xc);
CHECK_OFFSET(s_vocalization_reply, reply_value, 0x0);
CHECK_OFFSET(s_vocalization_reply, flags, 0x4);
CHECK_OFFSET(s_vocalization_reply, line_type, 0x6);
CHECK_OFFSET(s_vocalization_reply, speaker, 0x8);
CHECK_OFFSET(s_vocalization_reply, event_type, 0xa);

/* One event rule in the dialogue tag. A direct reply builds the same record for the speaker tests. */
struct s_vocalization_rule
{
	short unknown00;  /* Direct replies set this to NONE. No rule test reads it. */
	short line_type;  /* the line this rule can choose */
	long reply_value;  /* No rule test reads it. */
	short speaker;  /* e_vocalization_speaker */
	union
	{
		short signed_flags;  /* the k_rule_ names in vocalization_selection.cpp */
		word flags;
		byte low_flags;
	};
	short subject;  /* _vocalization_subject_*, or any other value for a line without a subject */
	byte unknown0e[0x6];
	short relation;  /* required team relation (_relation_ names in vocalization_selection.cpp), zero for any */
	short detail;  /* event detail, zero for any */
	short minimum_threat;  /* The speaker's smoothed threat must reach the threshold selected by a positive
	                          e_dialogue_threat_level in ai.cpp. Zero and NONE skip the test. */
	short style_default_index;  /* default_index of the speaker's style. Zero allows the others too, at less weight. */
	byte unknown1c[0x4];
	/* One-based behavior classes. Zero allows any class. */
	short target_actor_type;
	short source_actor_type;
	/* Conditions for vocalization_is_object_match, from e_vocalization_object_condition in
	   vocalization_conditions.cpp. */
	short source_test;
	short target_test;
	/* Both object types are names from the first AI properties block. Zero skips the test.
	   A unit can also match through its vehicle or current weapon. */
	long source_object_type;
	/* Separation or direction from target to source, from e_dialogue_distance_test in vocalization_selection.cpp.
	   Zero skips the test. */
	short distance_test;
	byte unknown2e[0x2];
	long target_object_type;
	byte unknown34[0x8];
	union
	{
		long signed_behavior_mask;
		/* Must include all bits of the speaker's behavior state, one for its alert state and one for its role
		   on foot or in a vehicle (actor_behavior_get_state_mask). */
		dword behavior_mask;
	};
};
CHECK_SIZE(s_vocalization_rule, 0x40);
CHECK_OFFSET(s_vocalization_rule, unknown00, 0x0);
CHECK_OFFSET(s_vocalization_rule, line_type, 0x2);
CHECK_OFFSET(s_vocalization_rule, reply_value, 0x4);
CHECK_OFFSET(s_vocalization_rule, speaker, 0x8);
CHECK_OFFSET(s_vocalization_rule, signed_flags, 0xa);
CHECK_OFFSET(s_vocalization_rule, flags, 0xa);
CHECK_OFFSET(s_vocalization_rule, low_flags, 0xa);
CHECK_OFFSET(s_vocalization_rule, subject, 0xc);
CHECK_OFFSET(s_vocalization_rule, relation, 0x14);
CHECK_OFFSET(s_vocalization_rule, detail, 0x16);
CHECK_OFFSET(s_vocalization_rule, minimum_threat, 0x18);
CHECK_OFFSET(s_vocalization_rule, style_default_index, 0x1a);
CHECK_OFFSET(s_vocalization_rule, target_actor_type, 0x20);
CHECK_OFFSET(s_vocalization_rule, source_actor_type, 0x22);
CHECK_OFFSET(s_vocalization_rule, source_test, 0x24);
CHECK_OFFSET(s_vocalization_rule, target_test, 0x26);
CHECK_OFFSET(s_vocalization_rule, source_object_type, 0x28);
CHECK_OFFSET(s_vocalization_rule, distance_test, 0x2c);
CHECK_OFFSET(s_vocalization_rule, target_object_type, 0x30);
CHECK_OFFSET(s_vocalization_rule, signed_behavior_mask, 0x3c);

/* One line type in the dialogue tag. Delays and movement pauses are in seconds. */
struct s_vocalization_definition
{
	byte unknown00[0x8];
	short parent_type;  /* less specific line to try for sounds and replies, or NONE */
	short priority;  /* at k_immediate_dialogue_priority and above the line bypasses the queue */
	byte unknown0c[0x8];
	/* What listeners learn from a line that brings no message of its own. 1 reports the speaker. 2 reports
	   an existing target, but a unit with an actor must be hostile to the speaker. Other values send no report.
	   See the _dialogue_report_ names in vocalization_listeners.cpp. */
	short listener_report;
	short maximum_alert_state;  /* Selection rejects an actor above the original line's alert limit before
	                               trying parent lines. Queued playback checks the chosen line's limit. */
	short animation;  /* speaker gesture (e_dialogue_gesture in vocalization_selection.cpp), zero for none */
	/* Compared with the priority of the preceding line. If another unit speaks that line, this one waits for its
	   end only if that priority is higher than this value. */
	short overlap_priority;
	real cooldown_minutes;  /* sound cooldown after all recordings have been used */
	real allowed_delay;  /* how late the queue may start this line */
	real start_delay;
	real notification_delay;  /* Seconds from the start of a queued line until the listener handler runs.
	                             It runs sooner if playback and the pause both finish first. */
	real post_playback_delay;
	real cooldown_seconds;  /* side cooldown for this line type, starting at submission */
	real weight;
	real speaker_pause;
	real target_pause;
	/* One-based animation channels for the speaker and listener. Zero disables the animation. */
	short playing_channel;
	short response_animation_channel;
	real player_silence_probability;  /* used when the target or source is player controlled */
	real silence_probability;
	byte unknown4c[0x4];
	long reply_count;
	s_vocalization_reply *replies;
	byte unknown58[0x8];
};
CHECK_SIZE(s_vocalization_definition, 0x60);
CHECK_OFFSET(s_vocalization_definition, parent_type, 0x8);
CHECK_OFFSET(s_vocalization_definition, priority, 0xa);
CHECK_OFFSET(s_vocalization_definition, listener_report, 0x14);
CHECK_OFFSET(s_vocalization_definition, maximum_alert_state, 0x16);
CHECK_OFFSET(s_vocalization_definition, animation, 0x18);
CHECK_OFFSET(s_vocalization_definition, overlap_priority, 0x1a);
CHECK_OFFSET(s_vocalization_definition, cooldown_minutes, 0x1c);
CHECK_OFFSET(s_vocalization_definition, allowed_delay, 0x20);
CHECK_OFFSET(s_vocalization_definition, start_delay, 0x24);
CHECK_OFFSET(s_vocalization_definition, notification_delay, 0x28);
CHECK_OFFSET(s_vocalization_definition, post_playback_delay, 0x2c);
CHECK_OFFSET(s_vocalization_definition, cooldown_seconds, 0x30);
CHECK_OFFSET(s_vocalization_definition, weight, 0x34);
CHECK_OFFSET(s_vocalization_definition, speaker_pause, 0x38);
CHECK_OFFSET(s_vocalization_definition, target_pause, 0x3c);
CHECK_OFFSET(s_vocalization_definition, playing_channel, 0x40);
CHECK_OFFSET(s_vocalization_definition, response_animation_channel, 0x42);
CHECK_OFFSET(s_vocalization_definition, player_silence_probability, 0x44);
CHECK_OFFSET(s_vocalization_definition, silence_probability, 0x48);
CHECK_OFFSET(s_vocalization_definition, reply_count, 0x50);
CHECK_OFFSET(s_vocalization_definition, replies, 0x54);

/* The consecutive rules for one event in the dialogue table. */
struct s_vocalization_rule_group
{
	short first_rule;
	short count;
};
CHECK_SIZE(s_vocalization_rule_group, 4);

// The global dialogue tag maps fallback requests such as pain cries to line types. The code makes such a request
// by a fixed number, the index of the entry, without an event or its rules.
struct s_dialogue_fallback_entry
{
	short line_type;
	short unknown02;
};
CHECK_SIZE(s_dialogue_fallback_entry, 4);

/* The dialogue tag named by the first AI globals block, shared by all speakers. Each voice also has a dialogue tag
   of its own (s_dialogue_definition_sounds in unit_dialogue_state.h), which gives its sound for each line type. */
struct s_vocalization_table
{
	long count;
	s_vocalization_definition *entries;
	byte unknown08[0x4];
	s_vocalization_rule *rules;
	byte unknown10[0xc];
	long group_count;
	/* One group per event. vocalization_collect_event_candidates advances by pairs
	   of shorts because direct indexing changes the generated code. */
	s_vocalization_rule_group *rule_groups;
	long fallback_count;
	s_dialogue_fallback_entry *fallback_entries;
};
CHECK_SIZE(s_vocalization_table, 0x2c);
CHECK_OFFSET(s_vocalization_table, count, 0x0);
CHECK_OFFSET(s_vocalization_table, entries, 0x4);
CHECK_OFFSET(s_vocalization_table, rules, 0xc);
CHECK_OFFSET(s_vocalization_table, group_count, 0x1c);
CHECK_OFFSET(s_vocalization_table, rule_groups, 0x20);
CHECK_OFFSET(s_vocalization_table, fallback_count, 0x24);
CHECK_OFFSET(s_vocalization_table, fallback_entries, 0x28);

/* Reads a named field of a dialogue line definition as the supplied type.
   Byte addressing keeps the compiler's register allocation in the speaker and reply loops. */
#define VOCALIZATION_FIELD(line, type, member) (*(type *)((byte *)(line) + offsetof(s_vocalization_definition, member)))

/* Returns the record of a live index without checking the salt. */
static __forceinline s_vocalization_record *vocalization_record_get(long index)
{
	return (s_vocalization_record *)(g_vocalization_records->data + (index & k_record_pool_index_mask) *
		sizeof(s_vocalization_record));
}

/* Returns the dialogue table that the first AI globals block names. Returns NULL if the game globals have no AI block
   or it names no dialogue tag. */
static __forceinline s_vocalization_table *vocalization_get_definitions(void)
{
	s_vocalization_table *result = NULL;
	s_tag_header_globals *globals = g_globals_tag;
	if (globals && globals->ai_globals_count > 0)
	{
		long tag_index = globals->ai_globals->dialogue_tag_index;
		if (tag_index != NONE)
			result = (s_vocalization_table *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	}
	return result;
}

#endif
