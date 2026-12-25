#ifndef VOCALIZATION_RECORDS_H
#define VOCALIZATION_RECORDS_H

#include "unit_dialogue_state.h"
#include "layout_checks.h"
#include "ai_globals_definition.h"
#include "globals.h"

enum
{
	k_dialogue_seat_limit = 64,
	k_first_player_representation = 0,
	k_second_player_representation = 1,
	k_immediate_dialogue_priority = 13,
	k_dialogue_look_priority = 0,
	_dialogue_look_at_object = 6,
	_vocalization_subject_target = 0,
	_vocalization_subject_source = 1
};

#define k_dialogue_look_seconds 1.5f
#define k_dialogue_look_extra_seconds 1.0f

// Event rules select a speaker independently of the subject of the line.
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

// A candidate pairs a line and its speaker with a subject, a sound and a weight for the draw.
struct s_vocalization_selection
{
	short type;
	short unknown02;
	long speaker_index;
	long target_index;
	long sound_tag_index;
	real weight;
};
CHECK_SIZE(s_vocalization_selection, 0x14);
CHECK_OFFSET(s_vocalization_selection, weight, 0x10);

struct s_vocalization_record
{
	byte unknown00[0x2];
	short type;
	long object_index;
	long sound_tag_index;
	short side;
	byte reply_to_same_side;
	byte unknown0f[0x1];
	long requested_time;
	long scheduled_time;
	short notification_delay_ticks;
	short post_playback_delay_ticks;
	short duration;
	short allowed_delay_ticks;
	union
	{
		s_sound_permutation_choice permutation;
		short permutation_index;
	};
	short priority;
	s_vocalization_context context;
	byte has_started;
	byte listeners_notified;
	byte unknown42[0x2];
	long parent;
	byte marked_for_release;
	byte unknown49[0x3];
	long dialogue_name;
	long next;
};
CHECK_SIZE(s_vocalization_record, 0x54);
CHECK_OFFSET(s_vocalization_record, type, 0x2);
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
CHECK_OFFSET(s_vocalization_record, permutation_index, 0x20);
CHECK_OFFSET(s_vocalization_record, priority, 0x22);
CHECK_OFFSET(s_vocalization_record, context, 0x24);
CHECK_OFFSET(s_vocalization_record, has_started, 0x40);
CHECK_OFFSET(s_vocalization_record, listeners_notified, 0x41);
CHECK_OFFSET(s_vocalization_record, parent, 0x44);
CHECK_OFFSET(s_vocalization_record, marked_for_release, 0x48);
CHECK_OFFSET(s_vocalization_record, dialogue_name, 0x4c);
CHECK_OFFSET(s_vocalization_record, next, 0x50);

static __forceinline s_vocalization_record *vocalization_record_get(long index)
{
	return (s_vocalization_record *)(g_vocalization_records->data + (index & 0xffff) * sizeof(s_vocalization_record));
}

struct s_vocalization_queue
{
	long cooldown_end_times[500];
	long first;
	short count;
	byte unknown7d6[0x2];
	long filter_object_index;
};
CHECK_SIZE(s_vocalization_queue, 0x7dc);
CHECK_OFFSET(s_vocalization_queue, cooldown_end_times, 0x0);
CHECK_OFFSET(s_vocalization_queue, first, 0x7d0);
CHECK_OFFSET(s_vocalization_queue, count, 0x7d4);
CHECK_OFFSET(s_vocalization_queue, filter_object_index, 0x7d8);

struct s_vocalization_reply
{
	long unknown00;
	byte flags;
	byte unknown05[0x1];
	short type;
	short speaker;
	short event_type;
};
CHECK_SIZE(s_vocalization_reply, 0xc);
CHECK_OFFSET(s_vocalization_reply, unknown00, 0x0);
CHECK_OFFSET(s_vocalization_reply, flags, 0x4);
CHECK_OFFSET(s_vocalization_reply, type, 0x6);
CHECK_OFFSET(s_vocalization_reply, speaker, 0x8);
CHECK_OFFSET(s_vocalization_reply, event_type, 0xa);

struct s_vocalization_rule
{
	short unknown00;
	short type;
	long unknown04;
	short speaker;
	union
	{
		short signed_flags;
		word flags;
		byte low_flags;
	};
	short subject;
	byte unknown0e[0x6];
	short relation;
	short detail;
	short minimum_threat;
	short variant;
	byte unknown1c[0x4];
	short target_actor_type;
	short source_actor_type;
	short source_test;
	short target_test;
	long source_object_type;
	short distance_test;
	byte unknown2e[0x2];
	long target_object_type;
	byte unknown34[0x8];
	union
	{
		long signed_behavior_mask;
		dword behavior_mask;
	};
};
CHECK_SIZE(s_vocalization_rule, 0x40);
CHECK_OFFSET(s_vocalization_rule, unknown00, 0x0);
CHECK_OFFSET(s_vocalization_rule, type, 0x2);
CHECK_OFFSET(s_vocalization_rule, unknown04, 0x4);
CHECK_OFFSET(s_vocalization_rule, speaker, 0x8);
CHECK_OFFSET(s_vocalization_rule, signed_flags, 0xa);
CHECK_OFFSET(s_vocalization_rule, flags, 0xa);
CHECK_OFFSET(s_vocalization_rule, low_flags, 0xa);
CHECK_OFFSET(s_vocalization_rule, subject, 0xc);
CHECK_OFFSET(s_vocalization_rule, relation, 0x14);
CHECK_OFFSET(s_vocalization_rule, detail, 0x16);
CHECK_OFFSET(s_vocalization_rule, minimum_threat, 0x18);
CHECK_OFFSET(s_vocalization_rule, variant, 0x1a);
CHECK_OFFSET(s_vocalization_rule, target_actor_type, 0x20);
CHECK_OFFSET(s_vocalization_rule, source_actor_type, 0x22);
CHECK_OFFSET(s_vocalization_rule, source_test, 0x24);
CHECK_OFFSET(s_vocalization_rule, target_test, 0x26);
CHECK_OFFSET(s_vocalization_rule, source_object_type, 0x28);
CHECK_OFFSET(s_vocalization_rule, distance_test, 0x2c);
CHECK_OFFSET(s_vocalization_rule, target_object_type, 0x30);
CHECK_OFFSET(s_vocalization_rule, signed_behavior_mask, 0x3c);

struct s_vocalization_definition
{
	byte unknown00[0x8];
	short parent_type;
	short priority;
	byte unknown0c[0x8];
	short listener_report;
	short maximum_alert_state;
	short animation;
	short overlap_priority;
	real cooldown_minutes;
	real allowed_delay;
	real start_delay;
	real notification_delay;
	real post_playback_delay;
	real cooldown_seconds;
	real weight;
	real speaker_pause;
	real target_pause;
	short playing_channel;
	short response_animation_channel;
	real player_silence_probability;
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
CHECK_OFFSET(s_vocalization_definition, response_animation_channel, 0x42);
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
CHECK_OFFSET(s_vocalization_definition, player_silence_probability, 0x44);
CHECK_OFFSET(s_vocalization_definition, silence_probability, 0x48);
CHECK_OFFSET(s_vocalization_definition, reply_count, 0x50);
CHECK_OFFSET(s_vocalization_definition, replies, 0x54);

// These reads need byte addressing to keep the compiler's register allocation in the speaker and reply loops.
#define VOCALIZATION_FIELD(line, type, member) (*(type *)((byte *)(line) + offsetof(s_vocalization_definition, member)))

struct s_vocalization_rule_group
{
	short first_rule;
	short count;
};
CHECK_SIZE(s_vocalization_rule_group, 4);

struct s_vocalization_table
{
	long count;
	s_vocalization_definition *entries;
	byte unknown08[0x4];
	s_vocalization_rule *rules;
	byte unknown10[0xc];
	long group_count;
	short *groups;
};
CHECK_SIZE(s_vocalization_table, 0x24);
CHECK_OFFSET(s_vocalization_table, count, 0x0);
CHECK_OFFSET(s_vocalization_table, entries, 0x4);
CHECK_OFFSET(s_vocalization_table, rules, 0xc);
CHECK_OFFSET(s_vocalization_table, group_count, 0x1c);
CHECK_OFFSET(s_vocalization_table, groups, 0x20);

// The first AI globals block names the dialogue tag shared by all speakers.
static __forceinline s_vocalization_table *vocalization_get_definitions(void)
{
	s_vocalization_table *result = NULL;
	s_tag_header_globals *globals = g_globals_tag;
	if (globals && globals->ai_globals_count > 0)
	{
		long tag_index = globals->ai_globals->dialogue_tag_index;
		if (tag_index != NONE)
			result = (s_vocalization_table *)g_tag_instances[tag_index & 0xffff].bytes;
	}
	return result;
}

#endif
