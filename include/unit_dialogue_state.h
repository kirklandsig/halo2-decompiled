#ifndef UNIT_DIALOGUE_STATE_H
#define UNIT_DIALOGUE_STATE_H

#include "base_definitions.h"
#include "ai_dialogue_requests.h"
#include "sound_permutation_reference.h"
#include "layout_checks.h"

/* The target of a spoken line and the details of the event reported to listeners. */
struct s_vocalization_context
{
	short rule_group_index;
	byte unknown02[0x2];
	long target_index;
	s_ai_event_payload listener_event;
};
CHECK_SIZE(s_vocalization_context, 0x1c);
CHECK_OFFSET(s_vocalization_context, rule_group_index, 0x0);
CHECK_OFFSET(s_vocalization_context, target_index, 0x4);
CHECK_OFFSET(s_vocalization_context, listener_event, 0x8);

/* A line for unit_dialogue_start. A higher priority usually interrupts a lower one.
   Only priority 15 works for a dead unit. The first delay counts ticks until listeners hear of
   the line, the second counts ticks after playback. The record index identifies the vocalization. */
struct s_unit_dialogue_request
{
	short priority;
	union
	{
		short entry_index;
		word entry_word;
	};
	long sound_tag_index;
	short notification_delay_ticks;
	short post_playback_delay_ticks;
	union
	{
		s_sound_permutation_reference permutation;
		short permutation_index;
	};
	byte unknown0e[0x2];
	long record_index;
	s_vocalization_context context;
};
CHECK_SIZE(s_unit_dialogue_request, 0x30);
CHECK_OFFSET(s_unit_dialogue_request, priority, 0x0);
CHECK_OFFSET(s_unit_dialogue_request, entry_index, 0x2);
CHECK_OFFSET(s_unit_dialogue_request, entry_word, 0x2);
CHECK_OFFSET(s_unit_dialogue_request, sound_tag_index, 0x4);
CHECK_OFFSET(s_unit_dialogue_request, notification_delay_ticks, 0x8);
CHECK_OFFSET(s_unit_dialogue_request, post_playback_delay_ticks, 0xa);
CHECK_OFFSET(s_unit_dialogue_request, permutation, 0xc);
CHECK_OFFSET(s_unit_dialogue_request, permutation_index, 0xc);
CHECK_OFFSET(s_unit_dialogue_request, record_index, 0x10);
CHECK_OFFSET(s_unit_dialogue_request, context, 0x14);

struct s_unit_dialogue_state
{
	long tag_index;
	long definition_name;
	long playback_label;
	s_unit_dialogue_request request;
	short cry_memory_ticks;
	short cry_count;
	short cry_pause_ticks;
	short severe_cry_ticks;
	long unknown44;
	byte started;
	byte listeners_notified;
	byte sound_finished;
	byte unknown4b[0x1];
	short sound_ticks;
	short notification_ticks;
	short pause_ticks;
	byte unknown52[0x2];
	long playing_sound_index;
};
CHECK_SIZE(s_unit_dialogue_state, 0x58);
CHECK_OFFSET(s_unit_dialogue_state, tag_index, 0x0);
CHECK_OFFSET(s_unit_dialogue_state, definition_name, 0x4);
CHECK_OFFSET(s_unit_dialogue_state, playback_label, 0x8);
CHECK_OFFSET(s_unit_dialogue_state, request, 0xc);
CHECK_OFFSET(s_unit_dialogue_state, cry_memory_ticks, 0x3c);
CHECK_OFFSET(s_unit_dialogue_state, cry_count, 0x3e);
CHECK_OFFSET(s_unit_dialogue_state, cry_pause_ticks, 0x40);
CHECK_OFFSET(s_unit_dialogue_state, severe_cry_ticks, 0x42);
CHECK_OFFSET(s_unit_dialogue_state, unknown44, 0x44);
CHECK_OFFSET(s_unit_dialogue_state, started, 0x48);
CHECK_OFFSET(s_unit_dialogue_state, listeners_notified, 0x49);
CHECK_OFFSET(s_unit_dialogue_state, sound_finished, 0x4a);
CHECK_OFFSET(s_unit_dialogue_state, sound_ticks, 0x4c);
CHECK_OFFSET(s_unit_dialogue_state, notification_ticks, 0x4e);
CHECK_OFFSET(s_unit_dialogue_state, pause_ticks, 0x50);
CHECK_OFFSET(s_unit_dialogue_state, playing_sound_index, 0x54);

#endif
