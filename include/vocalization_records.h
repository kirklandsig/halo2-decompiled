#ifndef VOCALIZATION_RECORDS_H
#define VOCALIZATION_RECORDS_H

#include "unit_dialogue_state.h"
#include "layout_checks.h"

struct s_audio_queue_node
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
		s_sound_permutation_reference permutation;
		short permutation_index;
	};
	short priority;
	s_vocalization_context context;
	union
	{
		byte started;
		bool has_started;
	};
	byte listeners_notified;
	byte unknown42[0x2];
	long parent;
	union
	{
		byte marked_for_release;
		bool release;
	};
	byte unknown49[0x3];
	long dialogue_name;
	long next;
};
CHECK_SIZE(s_audio_queue_node, 0x54);
CHECK_OFFSET(s_audio_queue_node, type, 0x2);
CHECK_OFFSET(s_audio_queue_node, object_index, 0x4);
CHECK_OFFSET(s_audio_queue_node, sound_tag_index, 0x8);
CHECK_OFFSET(s_audio_queue_node, side, 0xc);
CHECK_OFFSET(s_audio_queue_node, reply_to_same_side, 0xe);
CHECK_OFFSET(s_audio_queue_node, requested_time, 0x10);
CHECK_OFFSET(s_audio_queue_node, scheduled_time, 0x14);
CHECK_OFFSET(s_audio_queue_node, notification_delay_ticks, 0x18);
CHECK_OFFSET(s_audio_queue_node, post_playback_delay_ticks, 0x1a);
CHECK_OFFSET(s_audio_queue_node, duration, 0x1c);
CHECK_OFFSET(s_audio_queue_node, allowed_delay_ticks, 0x1e);
CHECK_OFFSET(s_audio_queue_node, permutation, 0x20);
CHECK_OFFSET(s_audio_queue_node, permutation_index, 0x20);
CHECK_OFFSET(s_audio_queue_node, priority, 0x22);
CHECK_OFFSET(s_audio_queue_node, context, 0x24);
CHECK_OFFSET(s_audio_queue_node, started, 0x40);
CHECK_OFFSET(s_audio_queue_node, has_started, 0x40);
CHECK_OFFSET(s_audio_queue_node, listeners_notified, 0x41);
CHECK_OFFSET(s_audio_queue_node, parent, 0x44);
CHECK_OFFSET(s_audio_queue_node, marked_for_release, 0x48);
CHECK_OFFSET(s_audio_queue_node, release, 0x48);
CHECK_OFFSET(s_audio_queue_node, dialogue_name, 0x4c);
CHECK_OFFSET(s_audio_queue_node, next, 0x50);

struct s_audio_queue
{
	long cooldown_end_times[500];
	long first;
	short count;
	byte unknown7d6[0x2];
	long filter_object_index;
};
CHECK_SIZE(s_audio_queue, 0x7dc);
CHECK_OFFSET(s_audio_queue, cooldown_end_times, 0x0);
CHECK_OFFSET(s_audio_queue, first, 0x7d0);
CHECK_OFFSET(s_audio_queue, count, 0x7d4);
CHECK_OFFSET(s_audio_queue, filter_object_index, 0x7d8);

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

struct s_audio_priority_definition
{
	byte unknown00[0x8];
	short parent_type;
	short priority;
	byte unknown0c[0xa];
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
	short animation_channel;
	byte unknown42[0x2];
	real player_silence_probability;
	real silence_probability;
	byte unknown4c[0x4];
	long reply_count;
	s_vocalization_reply *replies;
	byte unknown58[0x8];
};
CHECK_SIZE(s_audio_priority_definition, 0x60);
CHECK_OFFSET(s_audio_priority_definition, parent_type, 0x8);
CHECK_OFFSET(s_audio_priority_definition, priority, 0xa);
CHECK_OFFSET(s_audio_priority_definition, animation, 0x18);
CHECK_OFFSET(s_audio_priority_definition, overlap_priority, 0x1a);
CHECK_OFFSET(s_audio_priority_definition, cooldown_minutes, 0x1c);
CHECK_OFFSET(s_audio_priority_definition, allowed_delay, 0x20);
CHECK_OFFSET(s_audio_priority_definition, start_delay, 0x24);
CHECK_OFFSET(s_audio_priority_definition, notification_delay, 0x28);
CHECK_OFFSET(s_audio_priority_definition, post_playback_delay, 0x2c);
CHECK_OFFSET(s_audio_priority_definition, cooldown_seconds, 0x30);
CHECK_OFFSET(s_audio_priority_definition, weight, 0x34);
CHECK_OFFSET(s_audio_priority_definition, reply_count, 0x50);

struct s_audio_priority_table
{
	long count;
	s_audio_priority_definition *entries;
	byte unknown08[0x4];
	s_vocalization_rule *rules;
	byte unknown10[0xc];
	long group_count;
	short *groups;
};
CHECK_SIZE(s_audio_priority_table, 0x24);
CHECK_OFFSET(s_audio_priority_table, count, 0x0);
CHECK_OFFSET(s_audio_priority_table, entries, 0x4);
CHECK_OFFSET(s_audio_priority_table, rules, 0xc);
CHECK_OFFSET(s_audio_priority_table, group_count, 0x1c);
CHECK_OFFSET(s_audio_priority_table, groups, 0x20);

#endif
